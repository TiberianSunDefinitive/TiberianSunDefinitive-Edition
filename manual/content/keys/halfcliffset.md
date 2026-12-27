---
key: HalfCliffSet
summary: Tile set holding the forty half-height cliff pieces, read at tile 1300.
see_also: [HalfCliffRamps, CliffSet, CliffRamps]
when_omitted:
  kind: value
  value: "-1"
  note: The theater has no half cliff set. A map that holds tiles 1300 to 1339 loses them (those cells become clear ground), and the debug log says how many cells.
---

A half cliff is a rock face two levels tall, half the height of the faces in [`CliffSet`](/keys/cliffset/). The set holds the same forty shapes in the same order, so piece 18 of one is piece 18 of the other at half the height.

Unlike every other `[General]` role, this one is not read in the theater's own run of sets. The value names a `[TileSetNNNN]` section past the last set of that run, and the set is read afterwards at a fixed place: its first tile is always 1300, in every theater, whatever the theater and `LATGEN.INI` hold before it. The set numbers and tile numbers between are filled with empty sets and tiles that have no image. A map therefore stores the same tile number for a half cliff piece in every theater, and the number does not move when a theater gains a set or a generated ground family.

```ini
[General]
HalfCliffSet=100

[TileSet0100]
SetName=Half Cliff Set
FileName=HCliff
TilesInSet=40
```

The debug log records where the set landed, as `[HALFCLIFF] <theater>: HalfCliffSet set 100 tiles 1300..1339`. The set is refused, with a `[HALFCLIFF] ERROR` line that gives the reason, when the section is missing, when the theater already holds a set with that number or a later one, when its tiles already run past 1300, or when the section declares more than forty tiles. A piece whose tile file is missing is reported the same way.

A section that declares fewer than forty tiles is read; the tile numbers after its last piece up to 1339 then hold nothing, and a map that uses them is reported in the log like a map whose set is missing.

A `LastTilesInSet` line in an earlier section shifts the tile numbers an older map stores. It does not shift the tiles of this set or of the ramp set: a map names them by the fixed numbers. Both shipped theater files have their `LastTilesInSet` lines commented out.

The random map generator builds half-height plateaus from this set and `HalfCliffRamps` when both are loaded whole at their fixed numbers, and leaves them out otherwise. Both sections need [`RequiredForRMG=true`](/keys/requiredforrmg/): without it the artwork is trimmed before a generated map can use it.

The tiles of `[TileSet0109]` are the same pieces with [a wall](/formats/theater-control/#walls-and-small-bridges) for a face, and the game takes each of them for the piece it stands for. The random map generator puts them where a road runs along a half cliff.

The tiles count as cliff wherever the game asks whether a tile is a cliff. What stops movement is the Rock land type the pieces' artwork carries, as with the full cliff set.
