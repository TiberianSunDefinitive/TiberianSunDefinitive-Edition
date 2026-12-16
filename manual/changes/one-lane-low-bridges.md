---
title: One-lane timber low bridges (OLOBRDG) and narrow map generator crossings
category: feature
release: 26.12.17
targets:
  - type: system
    id: map-generation
    effect: changed
  - type: key
    id: BridgeRepairHut
    effect: changed
---

Adds a one-cell-wide timber low bridge (`OLOBRDG01..28`, `OLOBRDGE1..4`), the one-lane sister of the two-lane `NLOBRDG` set:

- **Overlay set**: 28 pieces and four shore ends for each direction, whole, damaged and broken, with `.TEM` and `.SNO` pictures. The set follows `NLOBRDGE4` in `[OverlayTypes]` with nothing in between, because the engine finds the pieces by their place in the list.
- **Bridge rules**: damage, collapse, repair and the repair hut search treat the wide, two-lane and one-lane sets alike; only the width differs. Vehicles cross in single file.
- **Map generator**: a rural dirt road that meets water still tries a two-lane bridge first. Where the two lanes cannot both land, it now tries a one-lane bridge on either lane of the road before giving up.

The set is used only with the Definitive rules, and only when the game data holds it; without it the generator places the bridges it did before.
