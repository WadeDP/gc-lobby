# Switching scenarios in a running server

On 2026-12-15, the Windows dedicated executable 1.9.0.42 switched worlds and restarted a GC Lobby scenario in place with zero clients. Treat this as a candidate for missions with identical addon sets. Keep the existing process restart for different sets, versions or startup settings.

## What ran

An isolated addon scheduled one request four seconds after the server game mode started. A profile marker prevented a second request. After the next game mode started, the probe waited another four seconds, recorded the world and `GameProject.GetLoadedAddons`, then requested graceful termination. Each row used one process, one RPL listener start and a fresh profile. All five exited with code zero after the second observation.

| Local log start | Request | Result |
| --- | --- | --- |
| 04-26-48 | Conflict Arland to Everon, same addon list | Both worlds reported core, game and probe |
| 04-27-49 | Same change, append marker GUID | Everon started without the marker |
| 04-28-28 | Start with marker, omit it from the request | Both worlds reported all four IDs including the marker |
| 04-29-34 | GC Eden Lobby world to Arland Lobby header | Both ran GC_LobbyGameMode with the same four IDs including GlobalConflictsLobbyDev |
| 04-30-06 | Restart GC Arland Lobby | Arland started again with the same four IDs |

The marker was available in the addon directory throughout. The third run confirmed it could mount at startup. The probe passed comma-separated addon GUIDs and an empty world systems configuration. The GC test used Lobby revision `b7464573` and destination `{07CBC01905A7B2BB}Configs/Missions/Gray/ArlandLobby.conf`. The logs included resource errors and entity catalog warnings during teardown. No crash occurred. Raw logs and test addons stay outside the release tree.

## Engine evidence

Ghidra 12.1.4 analysis of ArmaReforgerServer.exe (SHA-256 `38944c818993237b1d19996a12fbbad841417133da98bfacb4e94c9d28d106b5`) resolved the script registrations at `140157020`. The inferred paths were

- `RequestScenarioRestart()` through `140160300` and `140160130`, reusing existing scenario and addon data.
- `RequestScenarioChangeTransition(missionOrWorld, worldSystemsConfig, addonList)` through `140160060`, passing all three arguments.

Both converge at `14015fdf0`, which queues WorldChange and stores the arguments. A true return confirms queuing only. The installed generated GameStateTransitions declaration describes an addon list, but the observed local multiplayer transitions retained the initial set. The analysis had demangling and register warnings. The runtime observations establish the results for these cases.

## Production boundary

[Scenario Reload Menu by TilW](https://reforger.armaplatform.com/workshop/606D03292879EF5B) reports a multiplayer regression starting in 1.6. The old local configuration and historical startup logs survived, but the original package was unavailable for source inspection. These tests exercised the engine calls directly.

The [local server launch mode](https://community.bistudio.com/wiki/Arma_Reforger%3AStartup_Parameters) used `-server` and local addons. The executable rejected `-config` with `-addons`. The local listener used all interfaces on port 2001 despite requested bind overrides. Use an isolated network for reproductions.

Before enabling rotation, test a private Workshop-configured server with connected players through repeated AAR-to-lobby changes. Check client retention, replication, role reset, new joins, backend scenario listing and the full GC pack. Require the target header, world and exact mounted versions to match the launch plan. Use a fresh per-transition acknowledgement so an old launch receipt cannot count as success. Fall back to the existing launcher on mismatch or timeout.
