# Role gear checks

Use a disposable Workbench test addon with these `scripts/Game` files,
GC Lobby Dev and the mission under test. Run only in offline Play. Nothing
runs at startup. Invoke the following methods explicitly via Reforger MCP on
the mission's `GC_LobbyManager`. Each step needs a settled frame before
reading the result. The helper calls the production menu and server handlers.
The harness never grants admin rights.

## Wookiee School

Start Preview as an authenticated local admin on `WookieeSchool`.

1. `KitSettings(0)` reports the briefing. In separate runs, use 2, 3 or 4 to
   disable Spotter, Sniper or Security via an ordinary admin submission.
2. `KitPhase(1, slot)` claims a slot and enters Briefing. FIA slots 1, 2
   and 3 correspond to those roles. `KitPhase(2, 0)` starts Match.
   Wait for `KitPhase(0, 0)` to report ownership.
3. `KitPhase(6, 0)` clears the actual local admin roles in this disposable
   session. `KitPhase(4, 0)` opens inventory. Loadouts open automatically
   for an eligible role. Use `KitState(0, "M67")` to inspect the offer and
   physical inventory, action 9 to inspect displayed counts,
   2 to select a matching row, 3 to search and 4 to select a category such
   as `Grenades`. A disabled role has no button or offer.
4. For Security issue five M67s. Check the inventory delta is five, with
   zero remaining. Close via `KitPhase(5, 0)`, reopen and check again.
   Fire a sixth request directly via `KitProbe(0, fullPrefab)`. A true
   result means dispatched. Confirm both inventory and allowance unchanged.
   Repeat with another role's rifle and after the deadline.
5. With allowance still available, `KitProbe` types 1–4 send a wrong slot,
   stale revision, wrong body and invalid storage respectively. Check for
   zero grants and zero charges. Type 5 calls the **admin** path. Check
   rejection and an audit record while logged out. In a fresh admin run
   use `KitPhase(3, 0)` first, then type 5 and verify success and audit.

The M67 resource is `{E8F00BF730225B00}Prefabs/Weapons/Grenades/Grenade_M67.et`.
The M21 resource is `{81EB948E6414BD6F}Prefabs/Weapons/Rifles/M14/Rifle_M21_ARTII.et`.

## Editor

In offline Play, disable Security in Preview with `KitSettings(4)` and
claim slot 3. Open ordinary inventory with `KitPhase(4, 0)` after handoff.
Use `KitEdit(action, value)` with an empty value unless specified.

1. `Files` opens Save / Load and reports state on subsequent calls.
   Compare `Button` with `Actions` against `Right` with `FIA_Security`.
   Check the same target and actions, then test `Back` and `Button` with
   `Dismiss`. `Bounds` accepts a widget name for layout checks.
2. `Button` with `RoleGear` or `GearAction` opens the shared catalogue.
   Use `Item` with `M67`, then `Limit` with `0`. Check the count drops
   without touching inventory. `ListLoad` twice discards edits. Check
   `AllSearch` and `AllItem` with a new item, then `AllLimit` with `3`.
   Compare `AllPane` and `Pane` for mirrored category rails and quantity.
   Test `AllCategory` with `Grenades`, independent searches, paging,
   canceling a quantity dialog and `ListBack`.
3. On a new disposable character, set a limit, use `ListBack`, set `Name` to a fresh name
   and use `Button` with `Save`. Check the new prefab, its inherited
   equipment, inline list, optional switches and dependency report.
   Reopen the panel and change a limit. Use `ListSave` twice and confirm
   the same character is updated. Confirm the original parent is unchanged.
4. Test selecting a second row with unsaved gear, closing with a draft
   and canceling the discard dialog. On another run, open the inventory
   catalogue via `KitPhase(3, 0)` and use `ListStart` to check that the
   same editor opens.

## Personal storage

In offline Play use `KitLocker(action, prefabSubstring)`. Action 0 reports
actual inventory, native removal eligibility, base stock, parked items
and available stock. Action 1 returns a carried item, 2 attempts an ordinary
ground drop, 3 withdraws one, 4 attempts an invalid storage move and 5
replays the last return. Check the same entity ID on return and withdrawal,
no duplicate stock, and no change on failed attempts. Test a starting weapon
with attachments as well as a newly issued item. Repeat 2 with inventory
closed. At expiry native removal eligibility should return.

`GC_TestGearInput(0, 0, "inspect")` reports actual rendered slot centers.
Use the returned coordinates with `right` or `down`, `drag`, `up` to exercise
the inventory handlers. A release over blank space should cancel a drag.

Also exercise a second client, rejoin, slot changes, Setup Zone expiry and
unrelated modes on a multiplayer test server when available. For dependency
coverage run `test_conditional_role_gear_includes_unplaced_item_and_provider`
in the mission launcher suite.

## Dedicated locker replication

Run on a dedicated test server with matching Lobby scripts and prefabs on
both clients. Confirm the locker prefab has a persistent root entity ID
in addition to its component IDs. Offline Play alone cannot catch this failure.

1. Claim FIA Sniper in Wookiee School. During setup, open inventory and take
   the green MICH 2000 helmet. Its allowance should change from one to zero.
2. Return the helmet to Loadouts. Leave it there while a second client joins
   the running match. Verify that both clients remain connected.
3. Take the returned helmet again. Confirm one helmet and zero remaining.
   Reconnect the second client while the locker still exists.
4. Check both client logs for a missing target storage, locker replication
   errors, failed node creation and invalid Frame0 slots. Verify that the
   equipment column remains visible after closing and reopening inventory.
