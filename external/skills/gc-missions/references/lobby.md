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

**The category title is the main heading for every briefing tab.** Set it once in `m_sTitle`. Start `m_sContent` directly with the briefing text. Never repeat the title in the body or add a second main heading, even with different wording or formatting. For example, when the title is `Mission`, begin with “Defend Brussels Farm for 40 minutes.”

Use the page names and relative order from `worlds/TemplateMission/TemplateMission_GC_Settings.et` in Missions. **Include only pages that give the player useful information.** Start with a public Summary and a Mission for each playable side. Add known enemy and friendly forces where relevant. Omit any other page that would repeat those facts, explain the interface or reveal a surprise.

| Order | Page title | What belongs here |
| --- | --- | --- |
| 0 | Summary | One or two plain, spoiler-free sentences describing the premise and objective before slotting. The title is the only heading. Omit slotting, setup, timers and rules. |
| 1 | Situation | Only context that changes how this side understands the task. Skip it when Summary already covers the setting. |
| 2 | Enemy Forces | Known or suspected composition and support. A short warning such as “Indirect fire expected” is enough. Keep timing, accuracy, safe areas, routes and scripted behavior private. |
| 3 | Friendly Forces | Unit type and strength in plain language. Add support or logistics only when players need the information to act. Skip crate inventories, internal names and unnecessary marker links. |
| 4 | Mission | Give a direct order with the task, place and any essential deadline. Add one short sentence if a consequence or required interaction could be missed. Leave hidden areas, trigger geometry and capture calculations out. |
| 5 | Comsig | Include only a verified communications plan that players need. Give actual net names and frequencies with units where applicable. Omit this page if settings are unknown or the radio interface already gives players what they need. Never infer command from slot order. |
| 10 | Mission Notes | Reserve for a non-obvious rule players must know to make a decision or avoid an unexpected loss. Omit when Mission covers it. No routine match timeline, AO explanation, ticket counts, setup countdown or JIP instructions. |

### Writing the pages

Read the win and loss conditions first. Describe the action players need to take, keeping implementation details in author notes. Distinguish what actually starts capture from what merely makes it likely. Verify deadlines against the match clock without publishing an event schedule.

Use plain sentences by default. Keep short pages free of subheadings. On longer pages, use subheadings or bullets only to separate distinct topics. Ask of each sentence “What would a player do differently knowing this?” Cut repetition, obvious map or HUD details and anything players should discover through play. Keep deliberate surprises intact even on faction pages.

For example, Brussels Farm uses one public page and three faction pages. The labels below are page titles, never repeated in the body.

- **Summary** — Cut off in Belleau Wood, CDF airborne troops must hold Brussels Farm until relief arrives.
- **Enemy Forces** — Russian VDV infantry supported by GAZ vehicles and BTRs. Indirect fire expected.
- **Friendly Forces** — Three squads of CDF infantry.
- **Mission** — Defend Brussels Farm for 40 minutes. Keep defenders at the farm to prevent its capture.

### Audience and verification

Author `GC_Briefing` entries on `GC_LobbyManager.m_aBriefings` with `m_sTitle`, `m_sContent` and globally unique `m_iOrder` values (0–32). Use one Summary for unassigned viewers (`LISTED_AND_UNASSIGNED`, no keys). For co-op, give the remaining pages to the playable faction. For TvT, share identical pages only where both sides may see every detail. Give distinct versions separate orders and faction keys, for example 1–5 and 10 for one side, 11–15 and 20 for the other. Preserve existing indices referenced by scripts or actions.

Read the unassigned preview and each side's pages in display order. Can the player identify the task and essential constraints without learning how events will unfold? Verify each claim against the roster, radio settings and actual mission logic. Check the rendered text for invalid tags, unresolved links and placeholders. Remove a broken link if plain text is sufficient.

Check `scripts/Game/Briefing/GC_Briefing.c`. `DEFAULT` without keys includes everyone. With `m_aFactionKeys` it targets listed factions. `LISTED_AND_UNASSIGNED` with no keys reaches only unassigned viewers. `ASSIGNED` reaches any assigned faction regardless of list. `HIDDEN` suppresses the entry. `m_eShowAtGameModeState` sets an inclusive phase threshold. `m_bInvertGameModeState` hides from that phase onward.

### Marker links and live checks

- Default to plain text. Keep the task and friendly composition readable without a link. If a map link is useful, use the exact entity name and put the interactive text inside a single plain paragraph, for example `<p>Meet at the <marker name="RelayPoint">relay</marker>.</p>`. Escape quotes in serialized resources. A bare marker outside `<p>…</p>` can replace the entire page with “Invalid GC Lobby briefing interaction tag.” Check `scripts/Game/UI/Briefing/GC_BriefingInteractiveRenderer.c` when troubleshooting.
- Use `MapMarker.et` with `GC_BriefingMarkerComponent`. Check imageset quad, label, rotation, color and size. For private intel set `m_bRestrictToListedFactions`, `m_aFactionKeys`, `m_bHideWithoutFaction` and phase gating. `GC_MapMarkerVisibilityAction` updates named markers while respecting phase rules.
- Reuse the current project, world and Play session for briefing checks. Compare the visible tabs and text with the saved orders, content and audience. For stale pages, check the loaded addon, inherited pages and runtime updates first. Preserve unsaved work and refresh in place. Reopen the affected world or restart Play only if required to load the changes.
- Select each visible page and verify that the category title appears once and the body begins with useful information. Exercise links, check logs for interaction errors and confirm no briefing reveals event times, barrage placement or other surprises. Check unassigned, faction, spectator and late-join views as relevant. State any missing live coverage.

## Examples to consult

Follow the header's World through layers and prefab parents. `$grp` can hold multiple instances and `+` can extend inherited lists.

- **Lobby** `worlds/examples/arland/Arland_Lobby_Layers/default.layer` shows the mode, nested Arland AI world, six briefing demos, marker links, HARD setup, shaded AO and playable groups. Use current sibling AI placement for new worlds. The objective marker and radius still need logic. Eden's separate managers are an older experiment.
- **Missions** `worlds/TemplateMission/` provides layers and briefing order. If duplicating, follow its READ ME, give settings a fresh identity and retarget the mode. Never edit the shared example.
- `Missions/anteante101/BlackestNight.conf` shows inline metadata, random events and spawns. Verify scheduling and live slots. `Missions/arc/LastBastion.conf` shows a separate catalogue, additive events and announce-only results. Check the actual ending. Compare `Missions/Perfk/RaceDayKunar.conf` and `RaceDayRuha.conf` for different providers on similar missions.
