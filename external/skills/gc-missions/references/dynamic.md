# Dynamic missions

GC wants missions that play differently each time and react to what players do. A static layout gets solved after one run. Treat replayability and AI reaction as design goals, not polish, and give them a section in the design and in the PR description.

Wade Pritchard's Ranger Raid (`worlds/Wade/RangerRaid/` and `Scripts/Game/Wade/RangerRaid/` in Missions) is the reference build for everything below. Read its layers and scripts before building similar features, and reuse its script classes as a starting point.

## What to aim for

Plan at least one feature from each group below for every mission where it fits. Note in the briefing plan what players may learn and what stays a surprise.

| Group | Examples |
| --- | --- |
| Randomized setup | The objective has several possible positions. The QRF comes from one of several directions. Patrol routes, guard posts or vehicle parks are drawn from a set. |
| Reacting AI | Patrols return to defend when the base is hit. The QRF launches on contact and hunts the players instead of sitting on a waypoint. Convoys under fire stop and dismount where they are. |
| A living world | Civilian traffic on the roads, civilians on foot in towns, vehicles coming and going from the enemy base, an officer walking his rounds. Garrison soldiers smoking, sitting or watching the approaches instead of standing still. |

## Randomization

- **Pick one of several.** Use `GC_RandomEventGroup` with `m_iPickCount 1` and one child `GC_Event` per variant. Ranger Raid's `qrf_direction` picks a north or south QRF and `cmd_node_position` picks one of five command vehicle positions. Each child carries its own spawns, waypoints and named entities.
- **Follow-up logic per variant.** Give each variant's entities distinct names (`cmd_node_pos_1` … `_5`) and write one condition event per variant (`cmd_node_destroyed_1` … `_5`). A final event with a `GC_ConditionGroup` set to Any combines them (`command_node_destroyed`). That way the ending does not depend on which variant fired.
- **Timing.** Add delay to a random child through `m_Advanced` (`GC_EventOptions.m_fDelay`) so players cannot learn a fixed response time. Do not print the delay in the briefing.
- **Briefing.** Describe the possibilities, not the result: "expect it along the MSR, from the north coast road or from the town", with a marker for each avenue. Keep the exact pick out of public text and markers.
- **Test every branch.** Force each child in turn, for example with a temporary single-child copy or a test hook outside the release tree. Confirm that the spawns, waypoints and ending work for every pick, then remove the forcing.

## AI that reacts

- **Recall patrols when the base is hit.** Use one event on `GC_AreaCondition` over the objective area, with the attackers' faction as targets. Give it one `GC_AssignWaypointsAction` per patrol, with `m_bReplaceExisting 1` and a Defend waypoint inside the base. Ranger Raid's `obj_area_entered` recalls the AO patrol, the forward patrol and the far western patrol. Spread the Defend waypoints so returning groups cover different sides. Patrols far out should take minutes to return, which rewards a fast raid.
- **A QRF that hunts.** Fire the QRF from the same trigger (or a random group of them). Vehicles drive to a drop point, the dismounts get out and every group then gets a refreshed Search and Destroy waypoint on the nearest enemy player, with some scatter. See `WADE_RR_ConvoyScript` and `WADE_RR_HuntScript`. Treat contact on the road as a drop: a convoy that is hit stops and fights where it is.
- **Stage the threat.** Keep the QRF spawn well outside the AO and out of sight, and delay it long enough for the raid to have a chance. Gunners should stay on their guns while crews and dismounts manoeuvre.
- Use native waypoints and Lobby actions first. Write a namespaced `GC_MissionScript` only for behavior they cannot express, such as repeated retargeting. Follow the [extension boundary](logic.md#extension-boundary).

## A living world

- **Idle garrison.** Place base-game `PatrolPoint_LoiterPoint.et` (sit, smoke, lean, loiter, push-ups) and `PatrolPoint_ObservationPoint.et` (binoculars) inside a Defend waypoint's radius. The Defend waypoint's Guarding preset sends part of the group to those smart actions. Set the loiter type and `m_vLookPosition` on the point's `SCR_AISmartActionSentinelComponent`. Put guards in towers and bunkers with small Defend waypoints at the platform.
- **Civilian traffic and pedestrians.** Spawn civilian vehicles on through-routes that start and end outside the AO, cap the number alive and spawn or remove them only where no player can see it (`WADE_RR_CivilianTrafficScript`). Populate towns with walkers and loiterers (`WADE_RR_CivilianPopulationScript`). Make AI and civilians friendly to each other so the AI never engages civilians on sight, while players must still identify their targets. Mention civilians in the briefing.
- **Base life.** Park empty vehicles in garages, drive vehicles in and out of the base on timers, run vehicle patrols along roads and walk an officer between buildings (`WADE_RR_BaseLifeScript`).
- **Performance.** Keep counts modest, despawn what has finished its route and check server frame time with the full roster on a dedicated server.

## Verify

Test every random branch and every reaction path in Play. Watch the recalled patrols reach their Defend waypoints, the QRF dismount and hunt, and civilians spawn and despawn out of sight. Record which branches were tested in the PR.
