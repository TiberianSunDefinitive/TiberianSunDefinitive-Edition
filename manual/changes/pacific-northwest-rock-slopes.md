---
title: Turn parts of the cliffs into slopes of fallen rock on random maps of the Pacific Northwest
category: feature
release: 26.12.20
targets:
- type: key
  id: CliffSet
  effect: changed
- type: key
  id: HalfCliffSet
  effect: changed
- type: format
  id: theater-control
  effect: changed
- type: system
  id: map-generation
  effect: changed
---

On a random map of the Pacific Northwest environment a part of the cliffs and half cliffs are slopes of rock, earth and roots instead of sheer faces. They stop units just as a cliff does. Before many of them one more row of cells is covered with fallen rock and closed; that never closes a way. Ramps, bridges, roads, Tiberium and start points keep plain cliffs around them, and symmetric maps stay symmetric.

The pieces are the tiles of `[TileSet0112]` to `[TileSet0114]`, from 1780 to 1971. Wherever the game asks what a tile is, it takes a slope for the plain cliff or half cliff it stands for. `[SlopeHeights]` tells the light how high the rock stands. A theater without these sections generates the same maps as before.
