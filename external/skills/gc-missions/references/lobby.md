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

Author `GC_Briefing` entries on `GC_LobbyManager.m_aBriefings` with unique `m_iOrder` (0–32), `m_sTitle` and `m_sContent`. Follow `worlds/TemplateMission/TemplateMission_GC_Settings.et` in Missions. Combine or omit irrelevant sections. Keep secrets out of public text.

| Order | What players need |
| --- | --- |
| Summary | Neutral premise, player split and restrictions before choosing a role. |
| Situation → Enemy Forces → Friendly Forces | Context, known opposition, available groups, assets and limitations appropriate to that side. |
| Mission | What to accomplish, where, and what counts as success. Link the actual objective markers. |
| Comsig | Command relationships, callsigns and communications that match the roster. |
| Mission Notes | Setup and release, AO, deadline and clock start, casualty rules, outcomes, JIP, respawn and special mechanics. |

Check `scripts/Game/Briefing/GC_Briefing.c`. `DEFAULT` without keys includes everyone. With `m_aFactionKeys` it targets listed factions. `LISTED_AND_UNASSIGNED` with no keys reaches only unassigned viewers. `ASSIGNED` reaches any assigned faction regardless of list. `HIDDEN` suppresses the entry. `m_eShowAtGameModeState` sets an inclusive phase threshold. `m_bInvertGameModeState` hides from that phase onward.

Use `MapMarker.et` with `GC_BriefingMarkerComponent`. Check imageset quad, label, rotation, color and size. Link the exact entity name via `<marker name="RelayPoint">View relay</marker>`. Escape serialized quotes. For private intel set `m_bRestrictToListedFactions`, `m_aFactionKeys`, `m_bHideWithoutFaction` and phase gating. `GC_MapMarkerVisibilityAction` updates named markers while respecting phase rules. Test links, readability and disclosure separately for unassigned, each side, spectators and late joiners.

## Examples to consult

Follow the header's World through layers and prefab parents. `$grp` can hold multiple instances and `+` can extend inherited lists.

- **Lobby** `worlds/examples/arland/Arland_Lobby_Layers/default.layer` shows the mode, nested Arland AI world, six briefing demos, marker links, HARD setup, shaded AO and playable groups. Use current sibling AI placement for new worlds. The objective marker and radius still need logic. Eden's separate managers are an older experiment.
- **Missions** `worlds/TemplateMission/` provides layers and briefing order. If duplicating, follow its READ ME, give settings a fresh identity and retarget the mode. Never edit the shared example.
- `Missions/anteante101/BlackestNight.conf` shows inline metadata, random events and spawns. Verify scheduling and live slots. `Missions/arc/LastBastion.conf` shows a separate catalogue, additive events and announce-only results. Check the actual ending. Compare `Missions/Perfk/RaceDayKunar.conf` and `RaceDayRuha.conf` for different providers on similar missions.
