# Mission data and verification

## Save and register

Read Lobby `scripts/WorkbenchGame/GC_CreateMissionHeaderPlugin.c`, `GC_MissionMetadataConfig.c` in the same directory, `scripts/Game/Mission/GC_CatalogMissionMetadata.c` and `external/source/mission-launcher/README.md`. Preserve authored work and register the world in its owning addon first. Inspect the saved files even when a step fails. The world may have saved before a later export error.

1. For a new GC submission, select the saved Missions Dev child subscene in edit mode. **GC → Create Mission Data** saves the world and builds `GC_MissionHeader` in the selected world's addon. Author becomes the folder. Name drops spaces and underscores for the filename. Check for both existing `Missions/` and legacy `Configs/Missions/` matches. Avoid duplicate headers, even if filenames differ.
2. Supply readable name, real author, short spoiler-free description, viable player range, era, actual mission type, objectives, player assets and optional imported image. `m_iPlayerCount` is the maximum. `m_GC_Catalog.m_iMinPlayers` must be positive and no larger. The form accepts up to 10000, which says nothing about session capacity. Use current choices, avoid leaving Testing or Broken on a playable submission. The image populates both `m_sLoadingScreen` and `m_sPreviewImage`.
3. For an existing header, edit authored values in place. Use **Refresh metadata only** after roster, asset, world or loadout edits. Preserve header and world GUIDs and exact registered paths in `.conf.meta` and `.ent.meta`. Inspect `World`, generated `m_sWorld` and `m_aPlayerSlots`. A compact header with `m_bExternalCatalog 1` requires its adjacent `<header>.conf.catalog`. Keep it in the same commit. Preserve existing compatibility data. Do not fabricate generated roster entries, application receipts or provider lists.
4. With no direct dialog operation, use supported Reforger MCP resource operations or equivalent saved-file authoring following the plugin contract. Verify resource registration, current references and export results. The CLI scan below cannot generate a new Workbench world snapshot. If a required export remains unavailable after recovery, report the precise gap and finish other tests without claiming readiness.

## Two separate saved-file checks

From the Workbench addons directory, replace the example header with the target's exact repository-relative path, using forward slashes. Run the [skill checker](../scripts/check_mission.py) and GC Lobby scanner.

```powershell
$mission = 'Missions/anteante101/BlackestNight.conf'
python "gc-lobby/external/skills/gc-missions/scripts/check_mission.py" "gc-reforger-missions/$mission"
python -B gc-lobby/external/source/mission-launcher/bulk_mission_metadata.py --check --mission $mission --cache-dir "gc-reforger-missions/external/metadata"
```

- The skill check examines standard saved GC files for identity, layer presence, catalogue and roster issues. Exit 1 indicates an error. Review warnings individually. A count mismatch can be intentional for variants or an attendance cap. Reconcile it with actual live slotting. The script neither loads the engine nor evaluates inheritance.
- Require the GC scanner report to show **current** for the requested header. A skipped broken mission is not a pass. Inspect `dependencyEvidence` and `unmatchedFactionKeys`. Resolve missing or ambiguous resources and registrations at source. Follow nested content including optional groups, identities, vehicles, scripted selections and terrain props. A marker filter alone does not imply an addon. Use `--repo`, `--assets`, `--stock` and `--workshop` if necessary for the actual checkouts and caches.
- `m_aRuntimeAddonIds` contains verified roots, not the whole authoring pack. Declare providers used dynamically with `m_GC_Catalog.m_aRequiredAddonIds`. The launcher also includes the header owner, server baseline and transitive dependencies. Verify that Units and equipment providers are selected when needed. Never edit the global baseline to mask a missing requirement.
- Prefer the native refresh. For a scoped runtime-only repair consult `build_mission_package.py --help` and use `--runtime-roots` before `--save-runtime-roots` with the exact inputs. Review and repeat `--check`. Unscoped bulk writes can affect unrelated missions and clear unresolved lists. `--all-metadata` is catalogue-wide and incompatible with `--mission`. Do not use it to fix a single header.

Use the fresh scan's `report.json` for the [extra-mod preview](mods.md). Compare against the player-facing pack and reconcile with the mounted set before submission. Repeat after any provider, version or mission change.

## Prove the actual mission

Use `$reforger` Workbench workflow and Reforger MCP directly. Preserve settings, test outside release addons and distinguish editor, listen host, remote player and dedicated authority. Capture the exact world/header, build, relevant revisions, provider set and logs. Stop only test instances you own and restore the prior editing context.

| Pass | Evidence to collect |
| --- | --- |
| Clean load | Save, reopen, verify correct terrain and child layer, compile, inspect resource and framework warnings. Check geometry from multiple viewpoints, spawns, paths, lighting, markers and unintended overlap. Resolve new errors. |
| Embedded Play | Use normal mission start with camera spawn off. Exercise unassigned preview → role selection → briefing → Match → AAR. Confirm actual available slots, ordering, claims, faction restrictions, briefing links, overview and map visibility. Inspect spawned loadouts and transport. |
| Remote peers | Check `workbench_multiplayer_status` and settings. Starting peers alone does not create a server. Verify each client connects, claims a role and deploys. Exercise opposite sides, contested claims, restrictions, communications, interactions, marker changes, disconnect/rejoin and late join. Check that private intel stays private. |
| Dedicated | Run a real local dedicated server with connected client(s) using supported multiplayer operations or the approved local diagnostic launcher. Exercise the target header and intended runtime provider set independently of full Workshop authoring. Verify startup identity and mounted dependencies, then play through the outcomes. A launch plan, process, receipt or listen session alone cannot establish a full dedicated pass. |
| Gameplay | Verify the map frame, setup enrollment and release, AO, AI routes and timed events. Compare time from release to objective arrival and completion with the deadline. Check whether missing roles, player losses or a disabled mission asset can leave the mission unwinnable and still running. Test at minimum and full attendance where feasible. Label simulations. |
| [Dynamic missions](dynamic.md) | Exercise each pick and reaction, including bypass and failure. Check what each side can learn, the hardest combination and an unforced run. |
| Outcomes | Exercise success, loss, timeout and simultaneous triggers. Test just below and at thresholds, including casualty counts for small teams. Verify the intended result, standard two-minute countdown (unless explicitly changed) and final AAR. Recheck tickets and waves where applicable. |
| Regression | Fix at the owning layer, save, refresh, repeat relevant authority and peer tests and review final diffs. Remove test fixtures and temporary timing changes. Recheck final production settings and launch from saved state. |

For JIP distinguish connection from teleport. Current Lobby defaults to Manual and normally opens at two minutes. Test the configured faction, opening, cutoff and eligibility, including a late arrival, an original player reclaiming a slot and an unavailable destination. Off disables teleport while joins may still work. Verify the late client's current phase, briefing, map and objective state.

Use isolated local profiles and unpublished files (`-Local` where supported). Public launch can fetch a different revision and run SteamCMD. Keep tests off production servers and redact credentials.

For failed joins compare client/server versions, provider identities, logs and replicated initial state. For later replication failures move a remote client through each populated area. Investigate repeated components, attachments and replication overrides. Isolate suspect layers in a disposable copy. Compare a known working mission before blaming the framework. Avoid deleting user content or weakening validation. Record the failing phase and first actionable error.

Report each test as passed, failed, blocked, untested or inapplicable with evidence. Disclose unavailable clients, provider mismatches, untested branches and scale limits. A full release claim requires dedicated gameplay verification.
