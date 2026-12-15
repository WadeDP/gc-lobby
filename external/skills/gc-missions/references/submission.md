# Shared changes and submission

## Decide whether a shared change is warranted

For existing Workshop content use [mod selection](mods.md). Before changing a shared mod or collection, check the owning project's branches, issues and PRs. Reuse existing fixes. Keep speculative ideas as notes. Document the case in the dependency PR.

1. **Need and impact.** State the concrete mission requirement or violated contract, affected players and scenarios, observed severity and why it matters now. Separate a regression from a new capability. A wiki mismatch is insufficient.
2. **Evidence.** Identify exact builds and providers. For a defect, give a minimal reproduction, expected vs observed behavior, log or live evidence, relevant code path and a control using a working example where possible. For a missing feature, demonstrate the failing use case and the boundary in the actual APIs or resources. Avoid inventing a failed test.
3. **Alternatives.** Show which existing prefab settings, events, conditions, flags, mission-local child assets and supported script hooks were evaluated. Explain each material shortcoming. If a local solution meets the need cleanly, use it.
4. **Ownership and scope.** Identify the correct repository, why a shared change is justified, users beyond this mission or the severity of a narrow defect, the smallest compatible fix, defaults and rollback. Account for multiplayer ownership, JIP, performance, old missions, unrelated modes and optional dependencies. Coordinate architectural or ownership changes with the project before implementation.
5. **Proof.** Add a focused regression check, compare before and after, test the mission and an unaffected control, and disclose outstanding risks. Keep fixtures out of production addons. Attach the case and evidence to the dependency PR. If evidence is weak, defer the shared change and proceed with viable mission work.

For example, a delayed action firing immediately warrants checking `m_bScheduleAction` first. An objective needing persistent interaction credit can use a mission flag. Neither alone justifies changing Lobby. For normal shared Units contributions, explain why the variant belongs in the library, what existing options lack, and verify other consumers.

## Route and submit

Read Missions `.github/pull_request_template.md`, Lobby `external/source/tools/Submission.md` and applicable AGENTS.md. Stay within the user's submission authorization.

Before a direct mission push or PR, require [Create Mission Data](verification.md#save-and-register) success on the final revision and accurate saved fields. Report the header, player range, captured slots and verified addon count. Re-export after changes. GC Tools cannot generate the world snapshot.

**Local-only boundary.** In Missions, `git ls-files -- external` must be empty. Check the staged diff and submission file list for stray working files. Never force-add, attach or upload local artifacts. Summarize relevant findings in the PR. Git ignores do not control Workshop packaging. Keep `external/` out of resource references and release staging, and verify its absence before publishing.

1. Always work and push directly on **main** for `burn0ut7/gc-lobby`. Do not create Lobby branches. For Missions, Units and Core under `Global-Conflicts-ArmA` and for `burn0ut7/gc-reforger-workshop`, target **dev**. Use scoped branches and contributor forks for submissions to those repositories unless Gray requests a direct push. Verify each upstream and target. Never force push.
2. Review one mission world per PR, with its metadata, catalogue, assets and scripts. GC Tools includes **all saved, unignored changes** and can combine them with a pending submission. It cannot save or export the world. Inspect Units and Missions first. Use an isolated Git/GitHub workflow if necessary to exclude unrelated changes or target the correct base.
3. Fetch reviewer changes. Update only the matching open request. Resolve ambiguous requests before writing. After mission closure or merge start a fresh mission branch and PR. Check remote state before retrying a failed operation.
4. Submit required dependencies first. Verify each head, target, status and merge order. Resolve conflicting, changed or closed-unmerged dependencies and retest the merged candidate. Units submission can succeed independently of Missions.
5. Show the [extra-mod preview](mods.md) for the exact candidate before submission. Refresh on rescan or revision. Put it in the PR description along with **every related PR's full URL**, including merged work. GC Tools may add Units automatically. Use reviewer comments if there is no Dependencies field. Resolve missing required links before upload. Keep review URLs out of player-facing data.
6. Read back the PR. Verify base, head, scope, checklist, checks, links and mod preview. Correct omissions while preserving reviewer edits. Return URLs, test gaps and remaining review or packaging steps. A PR does not publish the mission.

## Mission PR body

Use the current upstream template first. Preserve its exact checklist and add details like the following. Only check a box when the stated test actually passed. Explain partial, blocked and inapplicable tests.

```markdown
# Overview
<type> (<min>-<max>) <title> by <author> on <terrain>
<What changed, the experience, objectives and audience. Include the header path.>
<For dynamic missions, describe what varies, what players can influence and how AI reacts.>

## Testing
- [ ] Briefing, map, slotting screen
- [ ] Setup timers / AO Limits
- [ ] Custom prefabs
- [ ] Key framework events and interactions (QRFs, etc)
- [ ] End conditions
- [ ] Playable in Dedicated Server Tool / Peer Tool

<Build, runtime scan, actual host and peer coverage, branches exercised, outcomes and omissions.>

## Comments for the reviewer
<Reproduction steps, choices worth checking, exceptions and known limitations.>

## Dependencies
<One full PR URL per related change, repository, reason, status and order, or None.>

### Extra mission mods
<Comparison pack, GUID and version. List every extra with title, Workshop GUID/link, tested version, direct or transitive reason and size. State None only after a complete comparison.>
<Combined additional size and unknowns. Dedicated test, client join and performance evidence.>
<Recommend main pack, separate pack or Seeder mission, with reason and any related PR URLs.>
```

If submission is outside the requested scope, keep the result local. For submission-ready work include the proposed PR body, actual known dependency URLs and precise remaining blockers.
