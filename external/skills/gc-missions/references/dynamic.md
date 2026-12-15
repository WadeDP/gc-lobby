# Dynamic missions

Start with a decision players can make differently on the second run. In the design, name what varies, how each side can learn about it, what players can do in response and what stays fixed. Keep the victory rule clear even when the situation is uncertain.

| Mission | Useful variation | Fairness check |
| --- | --- | --- |
| COOP raid | Pick a records site. Recall a patrol when the alarm sounds. | Can a small team find the records and extract before the deadline? Can it avoid or delay the response? |
| TVT attack/defend | Let defenders choose dispositions inside setup limits. Give attackers time and cover to scout. | Compare both sides' travel from setup release, including the fastest rush. Keep human plans secret. Human choices alone can supply the variation. |
| Convoy or escort | Vary a road closure or patrol route. Give advance warning at a junction. | Can the largest required vehicle turn and take the alternate route? What if the lead vehicle stops? |

Check the hardest **combination** at minimum and full attendance. Pairing the longest approach with the earliest reserve can break two otherwise fair choices. Couple related choices in one branch or remove the bad pairing. Keep spawn safety, AO limits, setup, transport capacity and time to finish valid in every case.

## Worked raid — one search, one result

Build on [mission logic](logic.md). These are authoring steps. The example gives team credit for finding records and lets any surviving team member extract.

1. **Brief the search.** “Find the records in the depot or the station, then reach Ferry Landing before the deadline.” Mark both candidates alike for the searching side. Give players a way to rule out the empty site, such as a visible records case at the selected location and a clear search area at each. Budget time to search the wrong site first. Keep the pick out of Summary, marker names and shared messages.
2. **Choose once on the server.** On the Lobby Manager, add a one-shot `GC_RandomEventGroup` with no conditions (Match start), `m_iPickCount 1` and two unconditional `GC_Event` children. Each calls its own initially false flag through `GC_FlagAction` (`DepotActive` or `StationActive`). Place a visible case via `GC_SpawnAction` at the corresponding named transform. Verify the actual spawn. A flag alone cannot prove it appeared.
3. **Gate progress.** For each site require Match, its active flag and the searching faction's players in its named search area for the intended hold. On success call the same one-shot `RecordsTaken` flag. Here the hold completes the search and the case is a clue. If the task requires carrying an item, check the actual named cargo at extraction. For separate site results, combine them with a `GC_ConditionGroup` set to Any, keeping each site's selection and completion together under All.
4. **Resolve once.** Require `RecordsTaken` and a qualifying player at Ferry Landing. Decide whether a player already waiting there counts. Keep the [deadline and casualty paths](logic.md#ending-the-mission) independent of the pick and any AI response. Specify tie priority, exclude competing results and check the standard 120-second countdown through AAR.
5. **Protect the critical path.** Child conditions filter the pool when the parent fires. A pick count of one can yield zero eligible children. Leave mandatory picks enabled, immediate and certain. If eligibility can run out, provide a deterministic fallback using the same eligibility rules. Never infer completion from an absent or unspawned entity.

## Make the response legible

- **Recall patrols.** Use a one-shot `GC_AreaCondition` event for the attacking faction's players entering a named alarm area after setup. Entry represents detection only if the design gives a reason, such as a monitored gate. Leave a bypass for a stealth route where appropriate. For each recalled group use `GC_AssignWaypointsAction` with its exact group name, `m_bReplaceExisting 1` and fresh, named Defend waypoints covering different approaches. Check what the patrol leaves unguarded.
- **Vary the reserve.** Latch the alarm in a mission flag. Trigger a separate one-shot random group on that flag. One child can send the reserve by the bridge after 45 seconds, another by the mill after 90. `GC_EventOptions.m_fDelay` is fixed per child and rechecks conditions. A player may leave the gate before it expires. Use the durable alarm for a committed response, or require continued presence if withdrawal should cancel it. Check pending responses during the ending countdown while Match continues.
- **Allow escape.** Stage the quick reaction force (QRF) out of view on a navigable route. Give it a reachable drop point and a bounded search around reported contact. Let players break contact. Check early contact, blocked roads, lost transport, dismounts and the search ending without contact. Avoid tracking hidden players by their live positions. Prefer native orders. Follow the [extension boundary](logic.md#extension-boundary) for any mission-specific behavior.
- **Count the right people.** Later reinforcements do not join the Match-start casualty cohort. Decide whether reserves should affect victory. Filter ambient groups and civilians out of player triggers and control checks. Test the result with the reserve absent.

## Give the area a routine

Use a [fixed sentry](content.md#static-ai-sentries) for a post that must stay occupied when a nearby patrol changes its route on alert.

Start with a sentry watching an approach, a patrol changing posts or an officer walking between buildings. Check that AI can reach observation and loiter points and leave them on alert. Add pedestrians or traffic where they affect identification or movement. Brief civilian presence and any consequences. Verify faction relations, crossings and road capacity. Cap active groups, keep arrivals and removals out of sight and leave occupied or mission-critical vehicles alone. Compare dedicated server frame time with the busiest response active and with ambient activity disabled.

Wade Pritchard's Ranger Raid inspired these patterns ([PR #4](https://github.com/burn0ut7/gc-lobby/pull/4)). If available in Missions, inspect `worlds/Wade/RangerRaid/` and `Scripts/Game/Wade/RangerRaid/` for examples. Keep new missions independent of its scripts.

## Prove the branches

Use the [verification workflow](verification.md). Force each choice in an isolated test copy, then replay the saved production mission with normal selection. Record the pick, trigger, observed response, result and untested cases in the [mission PR](submission.md#mission-pr-body).

| Exercise | Expected evidence |
| --- | --- |
| Each site, wrong site first, early extraction | Only the selected search gives credit. Each pick reaches the same intended ending. |
| No eligible choice, missing clue, failed reserve | The fallback works where needed. Flag a missing required clue as a defect. Optional AI failure cannot block victory. |
| Bypass, entry, withdrawal, re-entry | The alarm follows the design. No duplicate reserve. Observe actual movement, arrival time and changed orders. |
| Opposing peer, reconnect, late join | The choice persists, authorized clues agree and private intel stays private. |
| Deadline during extraction, casualty threshold, fresh round | One intended result reaches AAR. Flags, orders and pending work reset for the next run. |
