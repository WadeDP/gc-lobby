"""Verify the Missions Dev checkout and native resource index before Workshop upload."""
import argparse
from pathlib import Path
import subprocess
import sys

from build_mission_package import Index, native_scalar_span, read_project
from mission_launch import QUALIFIED, field, root, tokens

REMOTE = "https://github.com/Global-Conflicts-ArmA/gc-reforger-missions.git"


def check_resources(repo, tracked, index):
    identities = {}
    errors = []
    checked = 0

    def resource(path, expected=None):
        if path not in tracked or path + ".meta" not in tracked:
            raise ValueError(f"Missing tracked resource or .meta for {path}")
        name = field(root(repo / (path + ".meta"))[1], "Name")
        match = QUALIFIED.fullmatch(name)
        if not match or match[2].replace("\\", "/").casefold() != path.casefold():
            raise ValueError(f"Invalid .meta path for {path}")
        key = match[1].upper()
        if expected and key != expected.upper():
            raise ValueError(f"World GUID mismatch for {path}")
        if identities.setdefault(key, path) != path:
            raise ValueError(f"Duplicate GUID {key} for {path} and {identities[key]}")
        if not index.owns(key, path):
            errors.append(f"Not indexed by Workbench: {path}")

    paths = {name.casefold(): name for name in tracked}
    for path in sorted(tracked):
        if not path.lower().startswith(("missions/", "configs/missions/")):
            continue
        if path.lower().endswith(".conf.meta") and path[:-5] not in tracked:
            errors.append(f"Missing header for {path}")
        if not path.lower().endswith(".conf"):
            continue
        if path == "Missions/0_LobbyHeader_Base.conf":
            continue
        try:
            resource(path)
            body = root(repo / path)[1]
            world = QUALIFIED.fullmatch(field(body, "World") or "")
            if not world or not world[2].lower().endswith(".ent"):
                raise ValueError("Expected a registered World")
            name = world[2].replace("\\", "/")
            resource(paths.get(name.casefold(), name), world[1])
            source = (repo / path).read_text(encoding="utf-8-sig")
            marker = native_scalar_span(source, "m_bExternalCatalog")
            if marker and tokens(source[slice(*marker)])[1] == "1" and path + ".catalog" not in tracked:
                raise ValueError("Missing .catalog")
            checked += 1
        except (ValueError, OSError) as error:
            errors.append(f"{path}: {error}")
    if errors:
        raise ValueError("\n".join(dict.fromkeys(errors)))
    if not checked:
        raise ValueError("No mission headers found")
    return checked


def verify(repo, sync):
    def git(*args):
        return subprocess.check_output(["git", "-C", str(repo), *args], encoding="utf-8").strip()

    if read_project(repo)[0] != "62D55563549DA97C" or git("branch", "--show-current") != "dev":
        raise ValueError("Select the Missions Dev checkout on dev")
    if git("status", "--porcelain"):
        raise ValueError("Resolve local changes before publishing")
    target = git("ls-remote", "--exit-code", REMOTE, "refs/heads/dev").split()[0]
    if sync and git("rev-parse", "HEAD") != target:
        git("fetch", "--no-tags", REMOTE, "refs/heads/dev")
        git("merge", "--ff-only", "--no-autostash", "--no-overwrite-ignore", target)
    if git("rev-parse", "HEAD") != target:
        raise ValueError(f"Checkout differs from GitHub dev {target}. Update mods before publishing.")
    tracked = set(git("ls-files", "-z").split("\0"))
    count = check_resources(repo, tracked, Index(repo / "resourceDatabase.rdb"))
    if git("status", "--porcelain") or git("rev-parse", "HEAD") != target:
        raise ValueError("Checkout changed during validation")
    print(f"Verified {count} mission headers and worlds at {target} in {repo}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=Path(__file__).resolve().parents[4] / "gc-reforger-missions")
    parser.add_argument("--sync", action="store_true", help="Fast-forward a clean dev checkout before checking")
    args = parser.parse_args()
    try:
        verify(args.repo.resolve(), args.sync)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f"Do not publish. {error}")
