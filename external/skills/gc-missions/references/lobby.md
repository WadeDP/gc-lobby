# World, map and briefing

## World setup

Save a terrain child subscene into Missions Dev. Check the active addon, unlocked mission layer and resource origin before placing entities. Use [mod selection](mods.md) for additional providers.

Follow `scripts/WorkbenchGame/GC_MissionTemplatePlugin.c` (**GC → Spawn GC Lobby Game Mode**) or its equivalent via Reforger MCP. The plugin can start New World and does not save. Place one `{A79C4E0A43DEB821}Prefabs/MP/Modes/GC_LobbyGameMode.et` with a terrain-matched `SCR_AIWorld` alongside it. Verify navigation on the selected terrain. The plugin maps Eden, Arland and Cain explicitly and discovers other candidates.

The mode inherits `GameMode_Lobby.et` and bundles perception, faction manager, chat and radio. Avoid duplicates. The plugin disables bundled perception on the instance if the terrain supplies it. Verify faction keys, alliances and actual resolved managers.

Keep systems in `default.layer`. Organize other layers by side or purpose. Give referenced entities unique names. Set actual time and weather via `SCR_TimeAndWeatherHandlerComponent`. The cloud preview is editor-only. Save, reload, inspect the diff and remove test/demo content.

## Setup and AO

Use closed polygons from `Prefabs/Logic/Mission/`. Inspect the relevant component on the placed instance.

- **SetupZone.et** enrolls eligible players starting inside on first observation in Match. Set `m_aFactionKeys` (empty allows all), `m_fDuration` (1–3600 seconds), safe start and behavior. SOFT uses an outside deadline, HARD returns players and FREEZE prevents movement. Test spawn edges, vehicle occupants and release. Setup consumes Match time. Choose whether the objective clock includes it.
- **AOLimit.et** enforces a continuing XZ boundary. Choose applicable factions, inside or inverted, priority and return or grace behavior. Limits combine. Equal priority favors hard return, then the earliest soft deadline. Check passengers, exemptions and re-entry.
- **Map appearance.** The AO prefab disables its `GC_MapShapeComponent`. On that component set `m_bEnabled 1`, `m_bAutoFrameMap 1`, `m_bFactionColor 0` and `m_LineColor 0 0 0 1`. For Arland-style outside shading enable `m_bFillEnabled` and `m_bInvertFill` with black `m_FillColor` (Arland alpha 0.906). Keep the usable interior clear. Inverting visual fill does not invert enforcement. Check both visibility and enforcement filters.
- Verify framing in lobby, briefing and first in-game map open. All visible opted-in shapes contribute to framing. Later openings preserve player pan and zoom. Check `scripts/Game/Map/GC_MapShapeComponent.c`, `Setup/GC_SetupZoneEntity.c` and `AO/GC_AOLimitEntity.c` under Game.

## Standard GC briefings

Start with these seven page titles in this order for each player's experience. Use the order from `worlds/TemplateMission/TemplateMission_GC_Settings.et` in Missions. The Brussels Farm briefing in `worlds/Burn0ut7/BrusselsFarm/BrusselsFarm_Layers/default.layer` shows the writing style. Derive all names, timings and rules from the mission being authored.

| Order | Page title | Default headings and content |
| --- | --- | --- |
| 0 | Summary | Write one or two plain, spoiler-free sentences describing the mission. The page title is the only heading. Omit slotting, setup, timers, respawns and other rules. |
| 1 | Situation | **PRELIMS** · Place, local time and relevant conditions. **SITUATION** · In two or three sentences, explain what just happened and why the objective matters. |
| 2 | Enemy Forces | **COMPOSITION & DISPOSITION** · What this side knows about the opposition and its whereabouts. **SUPPORT** · Known or possible assets. Distinguish reports from confirmed facts. Keep hidden triggers, routes and random selections secret. |
| 3 | Friendly Forces | **COMPOSITION** · Identify the player's unit, available groups and starting locations. **SERVICE & SUPPORT** · Where to find transport, supplies and medical support, including important limits. |
| 4 | Mission | **MISSION STATEMENT** · Lead with a bold order giving the task, place and deadline. State exactly what counts as completion. **OBJECTIVE AREA** · Link visible objectives or describe an unmarked area using landmarks and boundaries. Distinguish it from the AO and setup zone. |
| 5 | Comsig | **CALLSIGNS** · Pair each callsign with its group. **COMMAND & SIGNAL** · Who leads, how to pass reports and which nets to use. Verify against the roster and radio settings. |
| 10 | Mission Notes | **END CONDITIONS** · Separate victory, defeat and any draw. Include thresholds, consecutive time requirements, resets and tie rules when relevant. **MATCH CLOCK** · List player-visible milestones in time order, including setup release and deadline. **NOTES** · Cover AO enforcement, JIP, respawn pools and intervals, and unusual mechanics. |

### Writing the pages

- Draft **Mission** and **Mission Notes** from the actual conditions and actions first. Then write the supporting pages. Preserve the display order above. Drop empty headings and adapt pages when the scenario warrants it. Never invent callsigns, frequencies, weather, timings or rules to fill space.
- Write **Summary** last as a short description of the premise and objective. For example, “Cut off in Belleau Wood, CDF airborne troops must hold Brussels Farm until relief arrives.” Leave role choices to the slotting screen and setup rules to **Mission Notes**.
- On the remaining pages, write directly to the player. Use plain verbs, short paragraphs and one fact per bullet. Use `<h2>UPPERCASE HEADING</h2>` inside a page, a blank line between sections and `<b>` sparingly for the order, outcomes and key numbers. Skip repeated page titles, long backstory and editor terminology.
- Use local time for the setting and elapsed `MM:SS` for the match clock. Name the clock origin and say whether setup counts. Distinguish a spawn from an arrival and an opening time from a deadline. Give a range for uncertain events only when players should know it.

Example for a fictional retrieval mission. Replace the facts and marker with verified ones.

```text
<h2>MISSION STATEMENT</h2>
<b>Deliver the records to the ferry before 30:00.</b>
The player carrying the records must enter the extraction zone alive.

<h2>OBJECTIVE AREA</h2>
Collect the records at the archive desk. The blue circle at the <marker name="Ferry">ferry landing</marker> marks extraction.
```

```text
<h2>END CONDITIONS</h2>
<b>Victory</b>  Deliver the records before time expires.
<b>Defeat</b>  Time expires with the records undelivered.

<h2>MATCH CLOCK</h2>
Elapsed from match start, including setup.
• <b>03:00</b>  Setup ends. You may leave the staging area.
• <b>30:00</b>  The ferry departs.
```

### Audience and verification

Author `GC_Briefing` entries on `GC_LobbyManager.m_aBriefings` with `m_sTitle`, `m_sContent` and globally unique `m_iOrder` values (0–32). Use one Summary for unassigned viewers (`LISTED_AND_UNASSIGNED`, no keys). For co-op, give the remaining pages to the playable faction. For TvT, share identical pages only where both sides may see every detail. Give distinct versions separate orders and faction keys, for example 1–5 and 10 for one side, 11–15 and 20 for the other. Preserve existing indices referenced by scripts or actions.

Read the unassigned preview and each side's pages in display order. Can a player choose a role without spoilers, find the objective, tell when they can move and explain what ends the match? Check all repeated numbers against the configured rules and each other. Remove placeholders and verify marker links as the intended viewer.

Check `scripts/Game/Briefing/GC_Briefing.c`. `DEFAULT` without keys includes everyone. With `m_aFactionKeys` it targets listed factions. `LISTED_AND_UNASSIGNED` with no keys reaches only unassigned viewers. `ASSIGNED` reaches any assigned faction regardless of list. `HIDDEN` suppresses the entry. `m_eShowAtGameModeState` sets an inclusive phase threshold. `m_bInvertGameModeState` hides from that phase onward.

Use `MapMarker.et` with `GC_BriefingMarkerComponent`. Check imageset quad, label, rotation, color and size. Link the exact entity name via `<marker name="RelayPoint">View relay</marker>`. Escape serialized quotes. For private intel set `m_bRestrictToListedFactions`, `m_aFactionKeys`, `m_bHideWithoutFaction` and phase gating. `GC_MapMarkerVisibilityAction` updates named markers while respecting phase rules. Test links, readability and disclosure separately for unassigned, each side, spectators and late joiners.

## Examples to consult

Follow the header's World through layers and prefab parents. `$grp` can hold multiple instances and `+` can extend inherited lists.

- **Lobby** `worlds/examples/arland/Arland_Lobby_Layers/default.layer` shows the mode, nested Arland AI world, six briefing demos, marker links, HARD setup, shaded AO and playable groups. Use current sibling AI placement for new worlds. The objective marker and radius still need logic. Eden's separate managers are an older experiment.
- **Missions** `worlds/TemplateMission/` provides layers and briefing order. If duplicating, follow its READ ME, give settings a fresh identity and retarget the mode. Never edit the shared example.
- `Missions/anteante101/BlackestNight.conf` shows inline metadata, random events and spawns. Verify scheduling and live slots. `Missions/arc/LastBastion.conf` shows a separate catalogue, additive events and announce-only results. Check the actual ending. Compare `Missions/Perfk/RaceDayKunar.conf` and `RaceDayRuha.conf` for different providers on similar missions.
