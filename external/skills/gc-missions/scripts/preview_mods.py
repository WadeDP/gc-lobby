"""Compare one current GC scanner report with a player pack. Print Markdown only."""
import argparse
import json
from pathlib import Path
import re
import sys

from check_mission import read, section, value

STOCK = {"5614BBCCBB55ED1C", "58D0FB3206B6F859", "6566A2D70498DA6B"}


def guid(raw):
    key = raw.strip('"').upper()
    if not re.fullmatch(r"[A-F0-9]{16}", key):
        raise ValueError(f"Invalid addon GUID {raw!r}")
    return key


def project(path):
    kind, body = read(path)
    if kind != "GameProject":
        raise ValueError(f"Expected GameProject in {path}")
    return (guid(value(body, "GUID")), value(body, "TITLE") or value(body, "ID"),
            {guid(x) for x in section(body, "Dependencies")})


def load(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def package(path, key):
    """Use only the installed revision's package, never add old cached versions."""
    version = None
    try:
        install = load(path.parent / "ServerData.json")
        if guid(install["id"]) != key or install["revision"].get("corrupted"):
            return None, None
        version = install["revision"]["version"]
        meta = load(path.parent / "meta")["meta"]
        if guid(meta["id"]) == key:
            for revision in meta["versions"]:
                if revision["version"] == version and not revision.get("corrupted"):
                    size = revision["package"]["totalSize"]
                    if isinstance(size, int) and size > 0:
                        return version, size
    except (KeyError, OSError, ValueError, TypeError):
        pass
    return version, None


def cell(text):
    return " ".join(str(text).split()).replace("|", r"\|").replace("`", "'").replace("<", "&lt;")


def size_label(size):
    if size is None:
        return "unknown"
    return f"{size / 1048576:,.2f} MiB" if size >= 1048576 else f"{size:,} B"


def preview(header, report, pack, workshop):
    repo = next((p for p in header.parents if (p / "addon.gproj").is_file()), None)
    if not repo:
        raise ValueError("Expected a header in its owning project")
    name = header.relative_to(repo).as_posix()
    data = load(report)
    coverage = data["coverage"][name]
    mission = data["missions"][name]
    _, body = read(header)
    roots = {guid(x) for x in section(body, "m_aRuntimeAddonIds")}
    evidence = mission.get("dependencyEvidence", {})
    if (coverage["status"] != "current" or not roots or roots != set(mission.get("roots", []))
            or not roots <= evidence.keys() or header.stat().st_mtime_ns > report.stat().st_mtime_ns):
        raise ValueError("Stale or incomplete evidence. Rerun the targeted GC --check scan.")
    pack_id, title, pending = project(pack)
    pack_version = package(pack, pack_id)[0] or "local manifest, version unverified"
    if not pending:
        raise ValueError("The selected pack has no declared dependencies. Verify the comparison manifest.")
    files = {}
    for path in workshop.glob("*/*.gproj"):
        try:
            key, _, _ = project(path)
        except (OSError, ValueError):
            continue
        files.setdefault(key, []).append(path)
    covered = STOCK | {pack_id}
    missing = set()
    while pending:
        key = pending.pop()
        if key in covered:
            continue
        covered.add(key)
        matches = files.get(key, [])
        if len(matches) != 1 or not package(matches[0], key)[0]:
            missing.add(key)
            continue
        pending.update(project(matches[0])[2] - covered)

    print("### Extra mission mods")
    print(f"\nCompared with {cell(title)} (`{pack_id}`, {cell(pack_version)}). "
          f"Mission scan covers {len(evidence)} non-stock addons.")
    if missing:
        print("\n**Incomplete pack comparison.** Check missing or ambiguous dependency manifests for "
              + ", ".join(sorted(missing)) + ". Any extras below are provisional.")
    extras = set(evidence) - covered
    if not extras:
        if not missing:
            print("\nNo extra addons in the scanned mission requirements.")
        return bool(missing)

    print("\n| Extra addon | Workshop GUID | Installed version | Reason | Package size |")
    print("| --- | --- | --- | --- | ---: |")
    total = unknown = 0
    for key in sorted(extras):
        matches = files.get(guid(key), [])
        label, version, size = "Verify provider", None, None
        if len(matches) == 1:
            label = project(matches[0])[1]
            version, size = package(matches[0], key)
        if size is None:
            unknown += 1
        else:
            total += size
        row = evidence[key]
        if key in roots:
            reason = "Direct - " + next(iter(row["references"]), "check declaration")
        else:
            reason = "Required by " + ", ".join(row["requiredBy"])
        print(f"| {cell(label)} | `{key}` | {cell(version or 'unknown')} | {cell(reason)} | {size_label(size)} |")
    subtotal = size_label(total) if total else "unknown"
    print(f"\n{len(extras)} unique extras. Known package subtotal {subtotal}. "
          f"Unknown sizes {unknown}. Actual transfer varies with client cache and version.")
    return bool(missing or unknown)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("header", type=Path)
    parser.add_argument("--report", type=Path, required=True, help="Fresh GC --check report.json")
    parser.add_argument("--pack", type=Path, required=True, help="Comparison pack addon.gproj")
    parser.add_argument("--workshop", type=Path, default=Path.home() / "Documents/My Games/ArmaReforger/addons")
    args = parser.parse_args()
    try:
        incomplete = preview(args.header.resolve(strict=True), args.report, args.pack,
                             args.workshop.resolve(strict=True))
        return 2 if incomplete else 0
    except (OSError, ValueError, KeyError, TypeError, AttributeError) as error:
        print(f"Cannot verify preview: {error}. Check the report, header and pack.", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main())
