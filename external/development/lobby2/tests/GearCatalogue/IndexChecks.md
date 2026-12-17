# Gear catalogue performance check

Copy only `scripts/Game/GC_IndexChecks.c` into a separate local test addon with GC Lobby Dev loaded. Keep the test addon out of Workshop builds. Open the same saved world and use the same mounts for both runs. Start offline Play, stay in Preview and use Reforger MCP to call `GC_LobbyManager.IndexCheck(int action)` on the active manager.

| Action | Result |
| --- | --- |
| 1 | Start a separate full catalogue using real frame deltas. |
| 0 | Inspect progress. Wait for processed to reach the total and a final log marker. |
| 2 | Export the finished catalogue to `$profile:GC_IndexChecks.tsv`. Save a copy before rerunning. |
| 3 | Read the actual inventory catalogue metrics without starting it. |
| 4 | Start a separate run supplying a 33 ms frame delta to exercise the minimum budget. This does not throttle rendering or simulate slower hardware. |

The test calls the same catalogue twice per frame. Check that `duplicateAdvances` stays at zero. Wall time includes the frames between calls. The `cpu` field sums elapsed time inside the two calls per frame. The slow-slice counts measure time inside indexing only. Native resource searches and loads are indivisible and can exceed the budget.

Compare each exported `gear` row (prefab, category, display name and discovering addon) and every `vehicle` prefab. Include duplicates and order. The `other` rows are non-portable inventory owners and the `scanned` rows include paths skipped before loading. Count console errors strictly between `GC_IndexChecks start` and `GC_IndexChecks end`. Check errors outside the interval separately.

## Wookiee School on 17 December 2026

The original scan on GC Lobby Dev revision `93493a31` used the same fixture with a single `Tick()` per frame. Workbench loaded the Missions, Units, Core and Lobby development projects, their dependencies and the offline test addon. The scan produced 905 selectable items and 311 vehicles. A finished scan can still report incomplete discovery when an addon search returns false or a prefab is unreadable.

| First scan in a fresh Workbench process | Original | Revised |
| --- | ---: | ---: |
| Time to first ten portable items | 179 ms | 99 ms |
| Total elapsed time | 28,742 ms | 4,826 ms |
| Time inside index calls | 8,963 ms | 2,207 ms |
| Calls exceeding 16 ms | 3 | 2 |
| Longest call | 37 ms | 43 ms |
| Error lines during the scan | 18,081 | 3,758 |

The exported gear rows and vehicle prefabs matched in order. Of 25,158 distinct non-empty resources, 15,239 were skipped before loading. No second request advanced the index in the same frame. The longest call increased by 6 ms. The 8–11 ms adaptive budget is a target between native calls, not a cap on an individual load.

The same 23 non-empty prefab IDs were unreadable in both runs. Many remaining errors involve invalid references, unknown classes and missing optional content in existing prefab chains. The comparison measures these specific local mounts and does not establish coverage for other packs or machines. In a separate warm-cache check, the admin inventory showed 905 items and all ten first-page previews. Searching for M67 and RGD-5 returned one result with a preview each. Supplying a 33 ms frame delta with the resources already cached produced identical exports with zero duplicate advances. These checks verify behavior only. Use the first-scan timings above for performance.

Recheck the skip rules if stock or GC folder conventions change. Explicit role lists and direct prefab checks bypass name and folder filtering.
