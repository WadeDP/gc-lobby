# GC mission standards

## Required design baseline

Start with every applicable standard below. Where the brief is silent, follow the standard. Depart only when the user directs otherwise or a specific mission goal calls for it. Keep the exception narrow, briefly explain material departures and apply the remaining standards. Aim for a fun session with meaningful choices for each side.

- **Balance.** For attack/defend, start near **2:1 attackers to defenders** as a planning guide. Adjust for terrain, travel time, assets, crew demands, AI, respawns and objectives. Asymmetry is welcome. Check that each side has a credible way to win and useful roles at both minimum and full attendance.
- **Assets.** Keep vehicles, distinctive loadouts and new mods that improve play. When options play equally well, prefer the smaller additional download. Check dependencies and server stability using [mod selection](mods.md).
- **Map and setup.** Create a black, auto-framed AO and timed setup zones. Choose duration and restrictions to fit each side. Verify that spawn footprints, intended routes and objectives work within those limits. See [Lobby](lobby.md).
- **Briefing.** Give everyone a spoiler-free Summary before slotting. Use the GC template order for faction briefings and spell out setup, time limits and outcomes in Mission Notes. Match what the map and rules actually do.
- **AI.** Give each group a purpose and appropriate waypoint sequence or trigger. Vary behavior where it adds interest. Deliberate static guards are fine. Verify the behavior in play.
- **Replayability and reaction.** Make each run play a little differently and make the AI respond to the players. Randomize something that matters (objective position, QRF direction or timing, patrols), have patrols and reserves react when the objective is hit, let a QRF hunt the players and populate the area with civilians and base life where they fit. See [dynamic missions](dynamic.md). Call these features out in the PR description.
- **Endings.** Give players a concrete objective beyond kill counts, a mission deadline and appropriate casualty limits. Define the result for each path and which wins if they coincide. Use Lobby's End Mission action with its standard two-minute countdown. See [logic](logic.md).

## Project and review

Workbench checkouts normally live under `~/Documents/My Games/ArmaReforgerWorkbench/addons`. Check active mounts, manifests, branches and existing edits. Keep Dev and release identities separate.

| Checkout | Dev GUID | Owns |
| --- | --- | --- |
| `gc-reforger-workshop` | `6B8E05204D634FA9` | Full authoring collection. Keep it out of the server baseline. |
| `gc-reforger-missions` | `62D55563549DA97C` | Mission worlds, headers, local content and per-scenario providers. |
| `gc-reforger-units` | `6156F2F771D5D73E` | Shared groups, characters, equipment, vehicles and loadouts. |
| `gc-reforger-core` | `623555110E2B2CA1` | Shared systems and third-party integration including ACE and CSI. |
| `gc-lobby` | `6A115D5DFF7ED870` | Phases, slot claims, framework, briefing, AAR and GC authoring tools. |

- Preserve author credit and valid resource identities. Check agreement before redesigning someone else's work. Prefer `worlds/<Author>/<Name>/<Name>.ent` with sibling `<Name>_Layers/` and local `Prefabs/`. New headers go in `Missions/<Author>/<Name>.conf`. Use PascalCase filenames without type or count.
- Use a concise title within the wiki's 50-character budget. Fill structured type and min/max fields. Keep compatible legacy names. Use `TVT (24-48) Last Bastion` style in submissions.
- Keep global overrides, generated navmesh dumps and test tooling out of missions. Use current GC equivalents for legacy PS and TilW features. Consult [wiki sources and migration notes](sources.md) when porting or checking historical guidance.
- Reuse art where possible. For new previews use licensed JPG source, To sRGB, 1920 × 1080 with the subject in the central 1152 × 360. Retain required source and imported resources. Check [Workshop terms](https://reforger.armaplatform.com/workshop-terms), rights and attribution. Avoid prohibited symbols, explicit extremist or atrocity depictions and direct recreations of ongoing conflicts.
