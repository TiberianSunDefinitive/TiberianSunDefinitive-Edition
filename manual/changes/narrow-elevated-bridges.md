---
title: Two-lane and steel truss elevated bridges, for road and railway
category: feature
release: 26.12.17
targets:
  - type: system
    id: map-generation
    effect: changed
  - type: key
    id: BridgeRepairHut
    effect: changed
  - type: key
    id: NarrowBridgeSet
    effect: added
---

Adds two narrow elevated bridges: a concrete one with a single lane each way (`NHBRDG`) and a one-lane steel truss (`THBRDG`), both directions, temperate and snow, each with a railway version.

- **Tiles and overlays**: one tile set, `NHRD01..36`, and four overlays that follow `OLOBRDGE4` in `[OverlayTypes]` with nothing in between, because the engine finds them by their place in the list.
- **Damage**: a damaged span falls whole at the next blow; the ends and piers stand. The wreck is concrete or steel like the bridge, and leaves piece by piece as a repair hut brings the span back.
- **Map generator**: places the road versions where a narrow road crosses a gap. Maps from a given seed can differ from those of earlier versions.

Without the new game data nothing changes.
