---
title: Give random maps of the Pacific Northwest slopes of gravel, forest and low plants, and landslides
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

The slopes on random maps of the Pacific Northwest environment are of five kinds: fallen rock, grey gravel, pale gravel, forest and low plants. Each slope is of one kind from end to end, and what grows and flows near it decides which. Forest slopes carry trees, with woods beside them, and in some of them the ground has given way in a landslide whose mud and trunks run out over the ground below. All of them stop units just as a cliff does, and none closes a way. A slope stays closed when its trees are gone. Symmetric maps stay symmetric and have no landslides.

The pieces are the tiles of `[TileSet0121]` to `[TileSet0127]` and `[TileSet0131]` to `[TileSet0137]`. `[TreeLift]` tells the picture how high the trees on a slope stand. A theater without these sections generates the same maps as before.
