# Dynamic missions

- **TVT.** Defender placement and attacker reconnaissance can provide enough variation. Compare the fastest rush with setup release and the longest route with the deadline at minimum and full attendance.
- **COOP.** Give players a clue and a choice. For a raid, mark both possible records sites equally, reveal the real one on approach and allow time to search the wrong site first.
- **One objective.** At Match start use a one-shot `GC_RandomEventGroup` with `m_iPickCount 1`. Each eligible child sets its own flag and places its clue. Require the active flag AND that site's search condition. Either site can set `RecordsTaken` for the same [extraction and endings](logic.md). Guarantee an eligible pick. Keep mandatory children immediate and certain.
- **Reaction.** On player entry at a monitored gate, recall a patrol with `GC_AssignWaypointsAction` and fresh Defend orders. Leave a bypass. For a committed QRF, latch the alarm in a flag. Randomize routes with different fixed delays. `m_fDelay` rechecks conditions, so transient entry can cancel the response. Search reported contact and allow escape.
- **Ambient life.** Pair a [fixed sentry](content.md#static-ai-sentries) with a patrol that changes its route on alert. Keep the sentry at the post. Cap groups, check routes and server cost, and exclude bystanders from triggers and victory counts.
- **Verify.** Force each branch in isolation, then run unforced. Check private intel on reconnect, missed triggers, duplicate responses, failed spawns and the hardest timing combination. Report coverage in the mission PR.
