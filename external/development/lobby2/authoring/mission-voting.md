# Mission voting

## Voting images

Use **1920 × 1080 (16:9)** for the shared loading screen and voting image. The entire 16:9
image fits on every display. Other ratios are center-cropped. Check the [local preview](../../../source/docs/voting-preview.html)
and follow the [mission image guide](../../../../README.md#mission-images) before importing it.

## Catalog configuration

The dedicated server reads `$profile:Lobby2Voting.json`, kept private on the machine and outside the addon package:

```json
{
  "url": "https://catalog.example/",
  "apiKey": "<same private machine key>"
}
```

The values are placeholders. Use the website base URL; a trailing slash is added when needed. The key is the same private machine key configured for the website's ingest service. Restrict file access to the dedicated server service account. Players use game owner RPCs; they never receive HTTP access or the key.

The server fetches `GET api/v1/catalog/voting?offset=0` using bearer authentication. The endpoint is server-only and returns pages of 25. Voting candidates are listed available catalog `.conf` headers with valid GUIDs. The game checks installed headers before offering them. Metadata `previewResource` values must name installed game resources, not web URLs.

## Player flow

At `POSTGAME`, the server samples the connected player count once when selecting the ballot. The top row favors capacity at or above the population and the bottom row favors capacity at or below it. The server excludes unknown capacities, unmet minimums and capacities more than 20% below population. At 20 players and above, the upper limit is 20% above population. Smaller groups can consider up to 15 extra seats, capped at 25 total. For example, 10 players can see missions for 8–25 and 20 players can see 16–24.

Each row first draws a TVT and a COOP at random, borrowing across rows when necessary. COTVT is distinct. Remaining seats draw from all eligible modes without replacement. The six choices are ordered by capacity. A shortage of a mode or of eligible missions relaxes the mix or leaves slots empty, never the population limits. The choices remain stable when players join or leave during voting. Each identity has one vote that can be changed. After 120 seconds, a random tie-break selects a winner; zero votes is also resolved randomly. The winner is revealed for 3 seconds, then the native game transition starts it and retains addons.

The first screen is the vote screen. Select a preview to vote. **Details** switches that card to the author, description and mods. **Preview** returns to the image without changing the vote. **Debrief** opens stats; **Back** returns to the vote screen. There is no header tab.

Website session counts and last-started UTC time come from existing `catalog_sessions` records in `running` or `completed` state. The catalog is fetched when POSTGAME starts, without postponing the two-minute deadline.
