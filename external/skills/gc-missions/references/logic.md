# GC mission logic

Use the current `gc-lobby/scripts/Game/MissionFramework/README.md` and authored classes under `Events`, `Conditions`, `Actions`, `Areas`, `Flags` and `Interactions`. Inspect `scripts/Game/GC_LobbyManager.c` for registration and `Runtime/GC_MissionRuleEngine.c` for actual dispatch. The runtime's compiled objects are internal. Check logs for `GC | Mission Framework` diagnostics even after successful compilation.

## Model the rules

For each outcome identify phase, conditions, persistent state, result, priority and a negative test. Use unique, stable names for world entities, events, flags and timers. Check inherited lists for duplicates.

- On `GC_LobbyManager` use `m_aMissionEvents` for `GC_Event` or `GC_RandomEventGroup` and `m_aMissionFlags` for `GC_MissionFlag`. A regular event has `m_sName`, `m_aConditions` and a nonempty `m_aActions` in execution order. No top-level conditions means Match start. Listed conditions are AND. Use `GC_ConditionGroup` for All, Any, None or Not all. Specify `GC_GameModeStateCondition` when a particular phase matters.
- For a player-triggered visual sequence, check that the installed Lobby includes `GC_PlayTimelineAction`. Use an Area Condition with Players on a named area and set the action's m_sTimeline to a separate named, replicated anchor with a concrete mission subclass of `GC_MissionTimelineComponent`. Follow the framework README's timeline contract. Keep player, clip, dust and sound choices in the mission. Verify real entry, silent catch-up and teardown. Client effects must never authorize gameplay.
- Default events are enabled, one-shot, immediate and certain. `m_Advanced` (`GC_EventOptions`) can delay **and recheck** conditions. Repeatable reacts to later matching notifications. A scheduled action is different. Enable `m_bScheduleAction` for `m_fActionDelay` to take effect. Zero scheduled seconds defers to the next update. Normal pending actions expire with Match. Check spawn-specific staging options separately.
- A random group chooses up to `m_iPickCount` distinct eligible children when the group triggers. Child conditions filter choices. They cannot trigger the parent. Child chance and delay still apply. Test no eligible choice and every possible branch. Avoid making completion depend on an optional random action.
- Use `GC_MissionEventCondition` for a previous event result. A one-shot remembers success, a repeatable result resets after its check cycle. For durable memory, define a flag and call it with `GC_FlagAction`. Default flags start false and accept one successful call. `GC_MissionFlagCondition` tests a positive count or its inverse. Direct count changes bypass call requirements. Resetting a flag does not reset events. Inspect `m_aAreaFlagObservers` and `m_aDerivedMissionFlags` for more complex state. Avoid feedback loops.
- `GC_TimerCondition` starts once at its selected phase (default Match) or waits for `GC_TimerAction`. Other conditions do not start it. Give action-controlled timers globally unique names even inside nested groups and flags. Explicitly restart a recurring timer. For a deadline after setup, account for setup in Match time or start a named timer on release. Verify the clock the briefing promises.

## Pick the right condition

| Need | Wiring and edge cases |
| --- | --- |
| Presence, extraction, a named vehicle or cargo | Place a named `RadiusArea.et` (3D) or closed `PolygonArea.et` (XZ) from `Prefabs/Logic/Mission/`. Use `GC_AreaCondition.m_sArea` and `m_Targets` with `GC_CharacterAreaTargets` or `GC_NamedAreaTargets`. Set count or proportion under `m_Requirement`. Default is at least one. Outside alone does not mean everyone. Check empty populations, missing names and brief crossings between samples. |
| Contested control | `GC_AreaControlCondition` takes `m_sArea`, `m_sFaction` and `m_fCaptureSeconds`. Default living players, 30 seconds. The selected faction must outnumber all other counted factions combined. Ties and empty areas pause and preserve the current result. An opposing advantage reverses progress or starts loss. Configure AI inclusion and excluded factions explicitly. A capture condition has its own memory. |
| Losses | `GC_CasualtiesCondition` uses a 0–1 fraction of living characters at Match start by starting faction and player/AI category. Empty cohort never passes. Later spawns do not enlarge it, respawn does not erase a death and disconnect is not death. Use `GC_LivingCharactersCondition` for current survivors anywhere, `GC_TotalDeathsCondition` for cumulative deaths and Area Condition for location. Confirm how later reinforcements should affect victory. |
| Player interaction | Place `Interaction.et` or give the same entity a `GC_MissionInteractionComponent` and `GC_MissionInteractionAction` on its Actions Manager. Match keys for multiple actions. Configure eligibility and single use. `GC_InteractionCondition` is a pulse during the check. Use `m_sCallFlag` to retain completion, and ensure the flag can accept the call. A rejected call does not undo use. |
| Spawns and waypoints | Use `GC_SpawnAction.m_Spawn` with a prefab, AI group, crewed vehicle or staging playable group as appropriate. `m_sLocation` names an existing transform. Verify ground clearance, facing and space. Supply actual crew and named waypoint orders. Staging playable groups must execute before Match. Use `GC_AssignWaypointsAction` for later changes. Confirm actual spawn, movement and failure paths on the server. |
| Respawn | Decide tickets, eligibility, location and timing independently. `GC_RespawnTicketsAction`, `GC_SetRespawnLocationAction` and `GC_WaveRespawnAction` cover separate responsibilities. One wave serves connected claimed KIA slots, normally costing one ticket per successful respawn. Check zero tickets and late joiners. |

### A continuous hold differs from majority control

For a full uninterrupted minute with only the selected side present, use `GC_AreaCondition` with `GC_CharacterAreaTargets` (players and the capturing faction), `GC_LocalFactionShare` (local, At least, `m_fRequiredShare = 1`) and `GC_AreaCaptureOptions` under `m_Capture`. Set `m_fSeconds = 60`, interruption to Reset and `m_bSkipDiscovery = 1`. Otherwise the first valid observation can establish control immediately. Check initial occupancy, an empty or contested area at 59 seconds, re-entry, then completion. The rule observes samples, so test timing at the configured interval. If ties should pause and an advantage should suffice, use Area Control instead.

## Ending the mission

Use `GC_EndMissionAction` for each terminal path. Choose the result, affected faction keys and message. Leave **Announce Only** and **Finish Immediately** off (`m_bAnnounceOnly 0`, `m_bFinishImmediately 0`). The first accepted ending starts Lobby's built-in 120-second countdown. Match and statistics continue until AAR. Another end request while pending has no effect. Avoid a second 120-second event delay. Check `Actions/GC_FrameworkActions.c` and `scripts/Game/Admin/GC_BoundaryAdmin.c`.

## Worked example — retrieve records and extract

This illustrates authoring choices, not literal serialized syntax. Replace the example faction, thresholds and names with the design.

1. Define false flag `RecordsTaken`. Place the named `ArchiveDesk` interaction for the intended faction, single use, Call Flag `RecordsTaken`. Mark `ExitZone` with a closed area and a separate map marker. The marker name goes in the briefing link and the area name goes in the condition.
2. For `ReturnRecords`, require Match, flag true and Area Condition on `ExitZone` with that faction's player targets and the chosen threshold. Specify whether any survivor, the original carrier or a proportion must arrive. A faction flag plus any survivor models team credit only. For physical cargo use a named entity requirement too.
3. For `Deadline`, use a Match timer and require that success has not already been awarded. Make competing branches mutually exclusive using explicit state or predicates. Decide what happens if the last qualifying arrival and timeout coincide. Test the actual ordering, including any delayed actions. Add a loss path if the team can no longer finish.
4. Route success, timeout and casualty outcomes to the appropriate ending. Check the countdown, message and actual AAR.
5. Test early exit, wrong faction, duplicate use, success, timeout, no survivors, simultaneous results, reconnect and an empty zone. A successful notification alone is insufficient.

## Extension boundary

Search for a native condition/action, mission-local prefab, flag composition or supported script hook first. If custom mission code is essential, use a namespaced `GC_MissionScript` subclass with `GC_CustomScriptCondition` or `GC_CustomScriptAction` in Missions. Validate settings without mutation. `Run(GC_LobbyManager manager)` executes synchronously on server authority. Keep conditions read-only. Test failure, repeat calls and cleanup. Do not add global hooks, poll the whole world or introduce new ownership systems. Apply [shared-change review](submission.md) to any proposed framework change.
