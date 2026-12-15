---
name: gc-missions
description: Design, build, port, test, review and submit Global Conflicts Arma Reforger missions with GC Lobby, GC Units, scenario logic, mission metadata and Workshop mod previews. Use $reforger alone for generic modding or standalone framework work.
---

# GC Missions

Use **$reforger** for source research, scripting, Workbench and live verification. Use Reforger MCP directly. Never use Computer Use or desktop-control substitutes. Preserve existing work and respect the requested scope.

**Local files.** Keep all non-Reforger mission work (notes, documents, references, drafts, scratch scripts, screenshots, logs and reports) under one local folder, `gc-reforger-missions/external/`. Use per-mission subfolders as useful. Before writing, ensure the Missions root `.gitignore` contains `/external/`, verify with `git check-ignore` and create the folder if absent. Never use Lobby's tracked `external/` for these files. Keep required game assets, metadata and catalogues in their native locations.

## Route the task before acting

Start every design, build, port and review with [GC standards](references/standards.md). Match the work to every applicable row and read the relevant sections before acting. Check the table again when the task changes. Reuse current guidance already read. For example, adding a playable role requires the roster, dependency and verification guides. For Workbench or scripting, also follow the routing table in **$reforger**.

| When you need to | Read | What to use |
| --- | --- | --- |
| Design, build, port or review a mission | [GC standards](references/standards.md) | Balance, player range, author, terrain, naming, project ownership and review criteria. |
| Set up the world, map, setup zones or AO | [Lobby and worlds](references/lobby.md) | Mode placement, AI world, map framing, enforcement and worked examples. |
| Write, change or troubleshoot a briefing | [Standard GC briefings](references/lobby.md#standard-gc-briefings) and [Live checks](references/lobby.md#marker-links-and-live-checks) | Default page order, useful intelligence, spoiler limits, audience, marker syntax and rendered tabs. |
| Change groups, roles, equipment, vehicles, AI or placement | [Units and content](references/content.md) | Actual playable roster, prefab inheritance, faction keys, loadout ownership and placement checks. |
| Implement objectives, timers, capture, events or endings | [Mission logic](references/logic.md) | Conditions, actions, precedence, outcomes and when custom scripting is warranted. |
| Choose addons, change resource dependencies or calculate downloads | [Mod selection](references/mods.md) | Required providers, server baseline, player download impact and Workshop preview. |
| Port older content or reconcile conflicting examples | [Sources and migration](references/sources.md) | Historical wiki guidance, migration decisions and claims to verify against current sources. |
| Save, register, test or deliver changes | [Verification](references/verification.md) | Header metadata, saved-file checks, live slots, dependencies, dedicated gameplay and evidence limits. |
| Modify shared mods or prepare a submission | [Shared changes and submission](references/submission.md) | Ownership, evidence, branch and PR workflow, required preview and related links. |

Keep this table current when adding, renaming or moving reference files.

## Delivery

Follow relevant repo instructions. Use `burn0ut7/gc-lobby` on `main` for Lobby source, examples, authoring tools and tests. The addon still uses its Dev identity. Prefer existing capabilities, active source, resolved resources and live behavior when examples disagree.

For a build, deliver a saved playable mission. Check the result against the standards and applicable verification steps. Fix unexplained deviations in scope or flag them in a review. Retest changes and distinguish evidence from untested assumptions.

Require strong evidence for shared changes. Preview extra addons before submission. Include the preview and every related PR URL in the mission PR body and verify it afterward. Keep publishing, merging and deployment separate from mission creation.
