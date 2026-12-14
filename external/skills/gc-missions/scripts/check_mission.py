"""Read-only checks for saved GC mission identities and catalogue consistency.

Run separately from GC Lobby's dependency scanner and live gameplay tests.
Supports ordinary Workbench native text, not resolved prefab inheritance.
"""
import argparse
from pathlib import Path, PurePosixPath
import re
import sys

TOKEN = re.compile(r'\s+|//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|[{}]|[^\s{}"]+', re.S)
RESOURCE = re.compile(r'\{([0-9A-Fa-f]{16})\}([^{}\r\n]+)')


def read(path):
    """Keep quoted GUIDs and nested slot names out of top-level fields."""
    text = path.read_text(encoding="utf-8-sig")
    tree = []
    stack = [tree]
    end = 0
    for token in TOKEN.finditer(text):
        if token.start() != end:
            raise ValueError(f"Unrecognized native text in {path}")
        end = token.end()
        word = token[0]
        if word.isspace() or word.startswith(("//", "/*")):
            continue
        if word == "{":
            child = []
            stack[-1].append(child)
            stack.append(child)
        elif word == "}":
            if len(stack) == 1:
                raise ValueError(f"Unexpected closing brace in {path}")
            stack.pop()
        else:
            stack[-1].append(word)
    if end != len(text) or len(stack) != 1 or not tree or not isinstance(tree[-1], list):
        raise ValueError(f"Incomplete native container in {path}")
    if any(isinstance(value, list) for value in tree[:-1]):
        raise ValueError(f"Multiple top-level containers in {path}")
    return tree[0], tree[-1]


def value(body, name, default=""):
    if body.count(name) > 1:
        raise ValueError(f"Duplicate {name}")
    if name not in body:
        return default
    pos = body.index(name) + 1
    if pos >= len(body) or not isinstance(body[pos], str):
        raise ValueError(f"Expected scalar {name}")
    return body[pos].strip('"')


def section(body, name, kind=None):
    if name not in body:
        return []
    pos = body.index(name) + 1
    if kind and body[pos:pos+1] == [kind]:
        pos += 1
        if pos < len(body) and isinstance(body[pos], str) and body[pos].startswith('"{'):
            pos += 1
    if body.count(name) != 1 or pos >= len(body) or not isinstance(body[pos], list):
        raise ValueError(f"Check native block {name}")
    return body[pos]


def ref(raw):
    match = RESOURCE.fullmatch(raw)
    if not match:
        raise ValueError(f"Invalid GUID-qualified reference {raw!r}")
    return match[1].upper(), match[2].replace("\\", "/")


def identity(path, repo):
    _, meta = read(Path(str(path) + ".meta"))
    guid, declared = ref(value(meta, "Name"))
    expected = path.relative_to(repo).as_posix()
    if declared != expected:
        raise ValueError(f"{path.name}.meta declares {declared}, expected {expected}")
    return guid


def check(header):
    header = header.resolve(strict=True)
    repo = next((p for p in header.parents if (p / "addon.gproj").is_file()), None)
    if not repo or header.suffix != ".conf":
        raise ValueError("Pass a .conf header inside its owning addon")
    kind, data = read(header)
    warnings = []
    if kind == "GC_ScenarioFrameworkMissionHeader":
        warnings.append("Scenario Framework header. Verify mode compatibility before adapting.")
    elif kind != "GC_MissionHeader":
        raise ValueError(f"Expected GC_MissionHeader, found {kind}")
    catalog = section(data, "m_GC_Catalog", "GC_CatalogMissionMetadata")
    mission_type = value(catalog, "m_sMissionType").upper()
    if mission_type == "BROKEN":
        raise ValueError("Marked Broken in catalogue. Diagnose before considering for launch.")
    scenario = identity(header, repo)
    world_id, relative = ref(value(data, "World"))
    rel = PurePosixPath(relative)
    if rel.is_absolute() or ".." in rel.parts or ":" in relative or rel.suffix != ".ent":
        raise ValueError(f"Invalid World path {relative}")
    world = (repo / rel).resolve(strict=True)
    if not world.is_relative_to(repo) or world.relative_to(repo).as_posix() != relative:
        raise ValueError(f"World must resolve to its exact path inside {repo}")
    if world_id != identity(world, repo):
        raise ValueError("World GUID differs from .ent.meta")
    kind, scene = read(world)
    if kind != "SubScene" or not ref(value(scene, "Parent"))[1].endswith(".ent"):
        raise ValueError("Expected a terrain subscene with an .ent parent")
    layers = list(world.with_name(world.stem + "_Layers").rglob("*.layer"))
    if not layers:
        raise ValueError(f"No saved layers for {world.name}")
    roots = section(data, "m_aRuntimeAddonIds")
    if not roots or not all(isinstance(x, str) and re.fullmatch(r'"[0-9a-fA-F]{16}"', x) for x in roots):
        raise ValueError("Missing or malformed runtime roots. Refresh mission data.")
    source = header
    if value(data, "m_bExternalCatalog", "0") == "1":
        source = Path(str(header) + ".catalog")
        kind, snapshot = read(source)
        if kind != "GC_MissionHeader":
            raise ValueError(f"Unexpected companion type {kind}")
    else:
        snapshot = data
    generated = section(snapshot, "m_GC_GeneratedMetadata", "GC_GeneratedMissionMetadata")
    if ref(value(generated, "m_sWorld")) != (world_id, relative):
        raise ValueError("Generated catalogue points to a different world")
    slots = section(generated, "m_aPlayerSlots").count("GC_MissionMetadataSlot")
    title = value(data, "m_sName")
    author = value(data, "m_sAuthor")
    stated = value(data, "m_iPlayerCount")
    maximum = int(stated) if stated else None
    minimum = int(value(catalog, "m_iMinPlayers", "0"))
    if not title.strip() or not author.strip() or minimum < 0:
        raise ValueError("Check title, author and minimum players")
    if maximum is None:
        warnings.append("No explicit m_iPlayerCount. Verify resolved maximum before submission.")
    elif not 1 <= maximum <= 10000 or minimum > maximum:
        raise ValueError("Invalid player range")
    if not value(data, "m_sDescription").strip():
        warnings.append("Missing overview")
    if len(title) > 50:
        warnings.append("Title exceeds the wiki's 50-character budget")
    legacy = re.match(r"^\S+\s*\((\d+)\s*-\s*(\d+)\)", title)
    if legacy:
        lo, hi = map(int, legacy.groups())
        if (minimum and minimum != lo) or (maximum and maximum != hi) or not 1 <= lo <= hi:
            warnings.append("Title range differs from structured limits or is invalid")
    if mission_type in ("TEST", "TESTING") or (not legacy and (not minimum or not mission_type)):
        warnings.append("Review mission type and player range before submission")
    if maximum is not None and slots != maximum:
        warnings.append(f"{slots} captured slots vs maximum {maximum}. Verify live capacity and variants.")
    if header.relative_to(repo).parts[:-1] != ("Missions", author):
        warnings.append("Check header destination against Missions/<Author>/ and existing conventions")
    print(f"{title} by {author} | scenario {scenario} | world {world_id}")
    print(f"{len(layers)} layers, {len(roots)} saved roots, {slots} slots in {source.name}")
    for warning in warnings:
        print("REVIEW:", warning)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("header", type=Path)
    try:
        check(parser.parse_args().header)
    except (OSError, ValueError) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        sys.exit(1)
