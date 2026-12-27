---
title: Let terrain objects of several cells fill all of them
category: fix
release: 26.12.20
targets:
- type: key
  id: Foundation
  scope: terraintype
  effect: changed
- type: key
  id: TemperateOccupationBits
  effect: changed
- type: key
  id: SnowOccupationBits
  effect: changed
---

A terrain object larger than one cell stood on a single cell unless its `Foundation` was one of `2x1`, `1x2`, `2x2`, `2x3`, `3x2` and `3x3`, and `3x5` was a block of four cells by two. It stands on the cells a structure of the same size does now.

Infantry could walk into such an object from any cell but its first. Its occupation bits count in every cell. When it goes, all of its cells open up to vehicles, and units and other objects in one of its cells are no longer lost from the map or found in another of them. In the original game only the ice floes `ICE01` to `ICE03` are that large. Hover units can pick another way past one of them.

A game saved before keeps the old state of the infantry places round such objects.
