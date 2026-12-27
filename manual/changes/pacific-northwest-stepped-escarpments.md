---
title: Widen parts of the cliffs into stepped escarpments on random maps of the Pacific Northwest
category: feature
release: 26.12.20
targets:
- type: format
  id: theater-control
  effect: changed
- type: system
  id: map-generation
  effect: changed
---

On a random map of the Pacific Northwest environment about half the cliff that has room before it is three to seven cells wide: the rock comes down from the rim in steps with shelves between them. All of it stops units on the ground just as a cliff does, and it takes its room from the low side alone. It closes no way, keeps 20 cells from every start point and stays symmetric on symmetric maps.

The pieces are the tiles of `[TileSet0119]` and `[TileSet0120]`, from 2040 to 2179. A theater without these sections generates the same maps as before.
