"""Stage or verify one GC Create Mission Data call. Run from the Missions root.

Only Reforger MCP reloads Workbench. This helper handles local files only.
"""
import argparse
import json
import re
import subprocess
import sys
import time
import uuid
from pathlib import Path

from check_mission import check, identity, read, ref, section, value

ROOT = Path.cwd().resolve()
LOCAL = ROOT / "external/mission-data"
PROFILE = ROOT.parent.parent / "profile"
SCRIPT = PROFILE / "scripts/WorkbenchGame/GC_MissionDataJob.c"
TEMPLATE = Path(__file__).with_name("GC_MissionDataJob.c.in")
CATALOG = Path(__file__).resolve().parents[4] / "scripts/Game/Mission/GC_CatalogMissionMetadata.c"


def choices():
    """Read the form's display labels, including the generated decade range."""
    source = CATALOG.read_text(encoding="utf-8-sig")
    result = {}
    for field, method in (("era", "Eras"), ("type", "MissionTypes"),
                          ("objectives", "Objectives"), ("assets", "ForceComposition")):
        body = source.partition(f"static ParamEnumArray {method}()")[2].partition("return choices;")[0]
        labels = [label for label, code in re.findall(r'new ParamEnum\("([^"]+)",\s*"([^"]*)"', body)
                  if code and code not in ("TEST", "BROKEN")]
        if not labels:
            raise ValueError(f"Cannot read {method} from {CATALOG}")
        if field == "era":
            years = re.search(r'int year = (\d+); year <= (\d+); year \+= (\d+)', body)
            if not years:
                raise ValueError(f"Cannot read decade range from {CATALOG}")
            start, end, step = map(int, years.groups())
            labels[:0] = [f"{year}s" for year in range(start, end + 1, step)]
        result[field] = labels
    return result


def resource(path):
    path = path.resolve(strict=True)
    guid = identity(path, ROOT)
    return "{" + guid + "}" + path.relative_to(ROOT).as_posix()


def fields(path):
    _, body = read(path)
    catalog = section(body, "m_GC_Catalog", "GC_CatalogMissionMetadata")

    def labels(key):
        return sorted(x.strip('"') for x in section(catalog, key))

    return dict(name=value(body, "m_sName"), author=value(body, "m_sAuthor"),
                description=value(body, "m_sDescription"), players=int(value(body, "m_iPlayerCount", "0")),
                minimum=int(value(catalog, "m_iMinPlayers", "0")), era=value(catalog, "m_sEra"),
                type=value(catalog, "m_sMissionType"), objectives=labels("m_aObjectives"),
                assets=labels("m_aPlayerAssets"), image=value(body, "m_sPreviewImage"),
                loading=value(body, "m_sLoadingScreen"), required=labels("m_aRequiredAddonIds"))


def validate(data):
    missing = []
    for key in ("name", "author", "description", "era", "type", "objectives", "assets"):
        val = data[key]
        if not val or any(not text.strip() for text in ([val] if isinstance(val, str) else val)):
            missing.append(key)
    if missing:
        raise ValueError("Missing authored fields: " + ", ".join(missing))
    if not 1 <= data["minimum"] <= data["players"] <= 10000:
        raise ValueError("Check minimum and maximum players")
    for field, allowed in choices().items():
        selected = data[field]
        for label in selected if isinstance(selected, list) else [selected]:
            if label not in allowed:
                raise ValueError(f"Invalid {field} {label!r}. Choose from {allowed}")
    if data["image"] and not ref(data["image"])[1].endswith(".edds"):
        raise ValueError("Expected a GUID-qualified .edds preview")


def stage(args):
    mode = args.mode
    source = args.source.resolve(strict=True)
    source.relative_to(ROOT)
    if mode == "refresh":
        if source.suffix != ".conf":
            raise ValueError("Expected the registered header .conf")
        data = fields(source)
        world = value(read(source)[1], "World")
        if world != resource(ROOT / world.split("}", 1)[-1]):
            raise ValueError("Header World must match the registered .ent exactly")
        header = resource(source)
        target = source.relative_to(ROOT).as_posix()
    else:
        if source.suffix != ".ent" or read(source)[0] != "SubScene":
            raise ValueError("Expected the registered mission subscene .ent")
        world, header = resource(source), ""
        data = {k: v.strip() if isinstance(v, str) else v for k, v in vars(args).items()
                if k not in ("mode", "source", "dry_run")}
        for k in ("assets", "objectives"):
            data[k] = sorted(set(data[k]))
        data.update(loading=data["image"], required=[])
        stem = re.sub("[ _]", "", data["name"])
        for part in (data["author"], stem):
            if not part or part in (".", "..") or re.search(r'[<>:"/\\|?*\x00-\x1f]', part):
                raise ValueError("Invalid author or filename")
        target = f'Missions/{data["author"]}/{stem}.conf'
        if any((ROOT / (prefix + target + suffix)).exists()
               for prefix in ("", "Configs/") for suffix in ("", ".meta")):
            raise ValueError("Header already exists. Inspect and refresh it.")
    validate(data)
    if not world.endswith(".ent"):
        raise ValueError("Expected a registered mission .ent")
    request = dict(data, mode=mode, world=world, header=header, target=target)
    if args.dry_run:
        print(json.dumps(request, indent=2, ensure_ascii=False))
        return
    if SCRIPT.exists():
        raise ValueError("A job is staged. Inspect its result before finishing or cancelling it.")
    job = uuid.uuid4().hex
    request["expires"] = int(time.time()) + 300
    LOCAL.mkdir(parents=True, exist_ok=True)
    SCRIPT.parent.mkdir(parents=True, exist_ok=True)
    (LOCAL / (job + ".json")).write_text(json.dumps(request, ensure_ascii=False), encoding="utf-8")
    with SCRIPT.open("x", encoding="utf-8") as out:
        out.write(TEMPLATE.read_text(encoding="utf-8").replace("__JOB__", job))
    print(f"Staged {mode} {job} for {world} -> {target}")
    print("Use Reforger MCP workbench_reload_scripts once within five minutes. Then run finish.")


def finish(cancel):
    source = SCRIPT.read_text(encoding="utf-8")
    match = re.search(r'JOB = "([0-9a-f]{32})"', source)
    if not match or source != TEMPLATE.read_text(encoding="utf-8").replace("__JOB__", match[1]):
        raise ValueError("Unrecognized profile script. Preserved it.")
    job = match[1]
    request = LOCAL / (job + ".json")
    receipt = PROFILE / f"GC_MissionData_{job}.txt"
    result = receipt.read_text(encoding="utf-8-sig") if receipt.exists() else ""
    if not cancel and not result.startswith(("SAVED\n", "FAILED\n")):
        raise ValueError(f"No final native result for {job}. Inspect the reload, logs and saved files before retrying.")
    data = json.loads(request.read_text(encoding="utf-8"))
    request.rename(request.with_suffix(".done"))
    SCRIPT.unlink()
    if result:
        receipt.rename(LOCAL / (job + ".txt"))
    if cancel:
        print("Staging removed. Inspect any partial output. No export verified.")
        return
    print(result.strip())
    if not result.startswith("SAVED\n"):
        raise ValueError("GC Create Mission Data failed")
    header = ROOT / data["target"]
    if data["header"] and resource(header) != data["header"]:
        raise ValueError("Registered header identity changed")
    if value(read(header)[1], "World") != data["world"]:
        raise ValueError("Saved header points to a different world")
    actual = fields(header)
    changed = [k for k in actual if actual[k] != data[k]]
    if changed:
        raise ValueError("Authored field mismatch: " + ", ".join(changed))
    _, body = read(header)
    roots = section(body, "m_aRuntimeAddonIds")
    snapshot = read(Path(str(header) + ".catalog"))[1] if value(body, "m_bExternalCatalog") == "1" else body
    generated = section(snapshot, "m_GC_GeneratedMetadata", "GC_GeneratedMissionMetadata")
    entities = int(value(generated, "m_iEntityCount", "0"))
    if (entities < 1 or f"refreshed for {entities} entities." not in result
            or f"Verified runtime addons: {len(roots)}\n" not in result
            or f"Header: $GlobalConflictsMissionsDev:{data['target']}" not in result.splitlines()):
        raise ValueError("Native export counts or target differ from the saved files")
    check(header)
    print("Native export and authored fields verified. Run the scoped addon check and mod preview.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_subparsers(dest="mode", required=True)
    actions.add_parser("choices", help="list submission labels from GC Lobby as JSON")
    create = actions.add_parser("create", help="stage a new header for a registered world")
    create.add_argument("source", type=Path, help="registered world .ent")
    for field in ("name", "author", "description", "era", "type"):
        create.add_argument("--" + field, required=True)
    for field in ("players", "minimum"):
        create.add_argument("--" + field, type=int, required=True)
    for field in ("objective", "asset"):
        create.add_argument("--" + field, dest=field + "s", action="append", required=True)
    create.add_argument("--image", default="", help="GUID-qualified imported EDDS")
    refresh = actions.add_parser("refresh", help="preserve authored fields and refresh metadata")
    refresh.add_argument("source", type=Path, help="registered mission header .conf")
    for action in (create, refresh):
        action.add_argument("--dry-run", action="store_true", help="validate and print JSON without staging")
    actions.add_parser("finish")
    actions.add_parser("cancel", help="remove an unexecuted or failed job after checking Workbench")
    args = parser.parse_args()
    if args.mode == "choices":
        print(json.dumps(choices(), indent=2))
        return
    if not (ROOT / "addon.gproj").is_file() or 'ID "GlobalConflictsMissionsDev"' not in (ROOT / "addon.gproj").read_text():
        parser.error("Run in the Workbench addons/gc-reforger-missions root")
    if getattr(args, "dry_run", False):
        return stage(args)
    if not PROFILE.is_dir() or subprocess.run(["git", "check-ignore", "-q", "external/mission-data/check"]).returncode:
        parser.error("Verify the Workbench profile and ignored Missions /external/ directory")
    if args.mode in ("finish", "cancel"):
        finish(args.mode == "cancel")
    else:
        stage(args)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as exc:
        sys.exit(f"ERROR: {exc}")
