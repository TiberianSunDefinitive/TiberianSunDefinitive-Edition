---
key: MountainSet
summary: Tile set of a theater's mountain blocks.
see_also: [CliffSet, BeachPieceSet, RegionSize]
when_omitted:
  kind: value
  value: "-1"
  note: Generated maps have no mountains.
---

The random map generator joins the tiles of this set into [mountain ranges](/systems/map-generation/#mountains). The [`[Mountains]`](/formats/theater-control/#mountain-blocks) section of the same file says what each tile is for, and without that section the set is not used. The set may hold up to 120 blocks; further tiles are ignored.
