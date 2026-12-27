---
key: SwampPatchSet
summary: Tile set of single swamp pools that lie on open ground.
see_also: [BeachPieceSet, WaterAmount, Vegetation]
when_omitted:
  kind: value
  value: "-1"
  note: Generated maps have no swamp pools.
---

Every tile of the set is one whole pool with its own edge, of any size, so it needs no transition pieces. The set may hold any number of tiles; the random map generator uses the first ninety-nine.

The generator lays pools on Pacific Northwest maps, one or a group of up to five at a place, with a wood round them. The places lie on the lowest ground, about two in three of them within nine cells of a lake or the sea. Their number follows the size of the map and the sum of [`WaterAmount`](/keys/wateramount/) and [`Vegetation`](/keys/vegetation/). A pool needs level clear ground with a free cell all round it, lies more than ten cells from every start, and is left out where it would close a way. On a map with 4-way [symmetry](/keys/symmetry/) only pools as wide as they are high are laid.

What a pool does to units follows from the land type of its artwork, as with any tile.
