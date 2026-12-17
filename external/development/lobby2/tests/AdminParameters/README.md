# Admin parameter checks

Load this directory as a separate test addon with GC Lobby Dev. Run explicitly through Reforger MCP on the server in a disposable US/USSR scenario. The fixture uses the connected player's current permissions.

1. Invoke `GC_TestAdminCatalog()`. Expect **PASS** for scoped keys, effects, authored defaults, private snapshots, same-revision logout refresh and stale snapshot rejection.
2. Author a boolean named `night` with Admin Only enabled and no faction, plus a US boolean named `reserve`. Leave their effects at NONE. Use a real connected player ID. Each successful call below toggles the mission rule.
3. Log in as admin without claiming a slot. Open Preview → Parameters. Check Mission is selected. Make an edit and verify that switching to US requires applying or reverting it. Revert, select US and check the normal admin override. Invoke `GC_TestAdminApply(playerId, true)`. Expect **PASS**, one revision increase and an updated admin view. Verify an ordinary client and a late joiner receive only the authored default for night.
4. Log out with a draft open. Confirm Mission disappears. Invoke `GC_TestAdminApply(playerId, false)` after logout, as a non-admin US CO, then again as an authenticated admin during Match. Expect **PASS** each time with no mutation. Inspect apply-parameters audit records for the requester, outcome and context on each attempt.
5. In Briefing, verify the US CO can edit reserve until the deadline. Verify an admin can override reserve during Match and neither player can edit after mission end. Check mission scripts and event callbacks fire only on committed changes.

## Workbench results

On December 17, 2026, embedded Workbench 1.9.0.42 passed the catalog and apply checks. An unslotted admin changed two integer settings in Preview with one Apply. A separate mixed catalog exercised the Mission and faction tabs, draft isolation, the faction override, rejection of mixed and stale submissions, and the Match lock.

In the mixed test, the connected US CO lost the native admin role with a two-row Mission draft open. The draft cleared. Of the three submissions for Mission, USSR and US, only US committed. After the test's 30-second CO deadline, all three were rejected with no revision change. The multiplayer transport and late-join checks still need separate clients.
