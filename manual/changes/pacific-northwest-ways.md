---
title: Lay coast roads, footpaths, retaining walls and small bridges on random maps of the Pacific Northwest
category: feature
release: 26.12.20
targets:
- type: key
  id: ShorePieces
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

A random map of the Pacific Northwest environment has one to four ways along its lakes and its sea: a road of one lane or a footpath on a wall above the water, most often where a cliff or a mountain leaves little room behind the shore. Infantry and vehicles can use them, where a plain shore is closed to them. From both ends a road leads on to another road or to open ground. One to three further roads and footpaths join settlements, bridges and single houses or run out of the map, and up to three run along the foot of a half cliff. Where a road runs along a half cliff, the cliff is held by a wall, and where a creek crosses a road, a small bridge of stone or logs leads over it.

The pieces are the tiles of `[TileSet0108]` to `[TileSet0111]`, from 1570 to 1775. Wherever the game asks what a tile is, it takes one of the walls for the plain shore or half cliff it stands for. A theater without these sections generates the same maps as before.
