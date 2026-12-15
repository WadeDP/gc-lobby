---
name: gc-missions
description: Design, build, port, test, review and submit Global Conflicts Arma Reforger missions with GC Lobby, GC Units, scenario logic, mission metadata and Workshop mod previews. Use $reforger alone for generic modding or standalone framework work.
---

# GC Missions

Use **$reforger** for source research, scripting, Workbench and live verification. Use Reforger MCP directly. Never use Computer Use or desktop-control substitutes. Preserve existing work and respect the requested scope.

**Local files.** Keep all non-Reforger mission work (notes, documents, references, drafts, scratch scripts, screenshots, logs and reports) under one local folder, `gc-reforger-missions/external/`. Use per-mission subfolders as useful. Before writing, ensure the Missions root `.gitignore` contains `/external/`, verify with `git check-ignore` and create the folder if absent. Never use Lobby's tracked `external/` for these files. Keep required game assets, metadata and catalogues in their native locations.

1. Start every design, build, port and review with [GC standards](references/standards.md). Apply them within the requested scope and follow relevant repo instructions. Establish the intended experience, author, terrain and player range. Use `burn0ut7/gc-lobby` on `main` for Lobby source, examples, authoring tools and tests. The addon still uses its Dev identity. Prefer active source, resolved resources and live behavior when examples disagree.
2. For a build, deliver a saved playable mission. Use the [standard GC briefing](references/lobby.md#standard-gc-briefings) by default when writing or revising briefings. Consult the relevant sections of [Lobby and worlds](references/lobby.md), [units and AI](references/content.md), [mission logic](references/logic.md), [dynamic missions](references/dynamic.md) and [mod selection](references/mods.md). Prefer existing capabilities.
3. [Register and test](references/verification.md) the saved result. Verify actual slots, dependencies and dedicated gameplay. Check the result against the standards before delivery. Fix unexplained deviations in scope or flag them in a review. Retest changes and distinguish evidence from untested assumptions.
4. Follow [shared changes and submission](references/submission.md) before modifying shared mods or opening PRs. Require strong evidence for shared changes. Preview extra addons before submission. Include the preview and every related PR URL in the mission PR body and verify it afterward. Keep publishing, merging and deployment separate from mission creation.
