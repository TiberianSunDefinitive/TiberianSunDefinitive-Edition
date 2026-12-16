---
key: HalfCliffRamps
summary: Tile set holding the ramp pieces of the half cliff set, read at tile 1340.
see_also: [HalfCliffSet, CliffRamps, RampBase]
when_omitted:
  kind: value
  value: "-1"
  note: The theater has no half cliff ramp set. A map that holds tiles 1340 to 1379 loses them (those cells become clear ground), and the debug log says how many cells.
---

A ramp through a half cliff is two cells long. Each piece holds one lane of two slope cells and the end of the cliff line beside it, and the pieces come in pairs, the lane's two sides, for each of the four directions a lane can climb: eight pieces. A wider ramp takes ordinary slope tiles of the same ramp type between the pair. The lane cells are open ground and the cliff ends are Rock.

The set is read like [`HalfCliffSet`](/keys/halfcliffset/): after the theater's own run of sets, at a fixed first tile, here 1340. The tile numbers up to 1379 are kept for the set, so it can gain pieces without moving anything, and a section that declares more than those forty is refused.

```ini
[General]
HalfCliffRamps=101

[TileSet0101]
SetName=Half Cliff Ramps
FileName=HRamp
TilesInSet=8
```

Every piece the section declares counts as cliff wherever the game asks whether a tile is a cliff, as the pieces of [`CliffRamps`](/keys/clifframps/) do.
