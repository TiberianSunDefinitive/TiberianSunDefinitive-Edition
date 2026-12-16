---
key: NarrowBridgeSet
summary: The tile set that supplies the narrow elevated bridges, concrete and steel truss.
see_also: [BridgeSet, TrainBridgeSet, BridgeRepairHut]
when_omitted:
  kind: value
  value: "-1"
  note: The theater has no narrow elevated bridges, and the random map generator places none.
---

The supplied theatres use set 102 at tiles 1380 through 1415, after the space reserved for half cliffs and ramps. Existing sets in the continuous run keep their tile numbers.

The value names a `[TileSetNNNN]` section of exactly 36 tiles. A section with another count is not used. The first twelve are the two-lane concrete bridge, the next twelve the one-lane steel truss, and the last twelve their railway versions, six of each.

The spans also need their four overlays in `[OverlayTypes]`, directly after `OLOBRDGE4`. The random map generator builds only the road versions, under the Definitive rules, and leaves them out when the overlays are missing.

Unlike [`BridgeSet`](/keys/bridgeset/), the ten `Bridge` position keys do not apply to this set: the order of its tiles is fixed.
