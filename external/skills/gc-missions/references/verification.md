# Mission data and verification

## Save and register

**GC → Create Mission Data is mandatory.** Use the script below with the correct mods and saved, registered Missions Dev child subscene active in World Editor edit mode. Check for pending unrelated edits first. The exporter saves the world. Look for an existing registered header referencing that world under both `Missions/` and `Configs/Missions/`.

- **New** — Pass the readable title, credited author, short spoiler-free overview, viable minimum, real player capacity, era, mission type, objectives and force types available to players. Use labels from Lobby `GC_MissionCatalogChoices`. An optional imported EDDS supplies both loading and preview images. Compare with the briefing, actual roles, objectives and assets. Resolve unknowns before submission. Never ship placeholder counts, Testing, Broken or an unexamined Other.
- **Existing** — Review and correct authored fields in place first, including scripted addon requirements. Use **Refresh metadata only** with the existing header. The dialog starts with blank defaults even for existing worlds. Refresh preserves authored data and resource identities. Never create another header to correct one.
- **Confirm** — Require native success, then reopen the saved files. Match the exact world path and GUID in `World`, `.ent.meta` and generated `m_sWorld`. Verify `.conf.meta`, every authored choice, `m_iMinPlayers`, `m_iPlayerCount`, generated slots against the roster and verified runtime roots. Include the adjacent `.conf.catalog` for `m_bExternalCatalog 1`. Preserve compatibility fields. Run both checks below.
- **Failure** — Inspect partial saves first. Registration or addon verification can fail after the world or header was written. Fix the cause and refresh the registered result. If still blocked, report the error and withhold delivery and submission. Never substitute copied metadata, fabricated receipts, scripted text generation or a standalone scanner.

### Parameterized export

From the Workbench `addons/gc-reforger-missions` root, use **one** of these with verified values. Repeat `--objective` or `--asset` for additional choices. Supply `--image` only for a registered EDDS. No form clicking is needed.

```powershell
$job = '../gc-lobby/external/skills/gc-missions/scripts/mission_data.py'
python -B $job create $world --name $title --author $author --description $overview --players $capacity --minimum $minimum --era $era --type $type --objective $objective --asset $asset
# OR, for the existing registered header
python -B $job refresh $header
```

Staging writes the request under ignored `external/mission-data/` and a temporary Workbench profile script. Verify the active project and world first. Within five minutes call Reforger MCP `workbench_reload_scripts` once and poll to completion. Reload stops Play. The script runs the same `GC_CreateMissionHeaderPlugin.SaveMissionData` as the form, guarded by exact resource identity. Run `python -B $job finish` after its native result arrives. This verifies saved fields and removes the temporary script. If the result is missing or still running, inspect Workbench, logs and files before retrying. Only use `cancel` to clean up an abandoned job after resolving its state.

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
- Keep scans read-only and scoped to one mission. Fix the inputs and rerun Create Mission Data when data is stale.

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
