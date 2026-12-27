---
key: BeachPieceSet
summary: Tile set of the logs, rocks and bones strewn on a beach.
see_also: [SandTile, ClearToSandLat, SwampPatchSet]
when_omitted:
  kind: value
  value: "-1"
  note: The beaches of generated maps hold loose stones only.
---

The random map generator lays these pieces on the [beaches of a Pacific Northwest map](/systems/map-generation/#beaches-and-swamp-pools), one on every ten to fifteen cells of a sand or stony beach and one on every five to eight of a rocky coast. The ground round a piece becomes sand for one cell where it is not sand already. A piece whose rock would close the way along the beach is left out, and on a map with 4-way [symmetry](/keys/symmetry/) only pieces as wide as they are high are laid.

A piece's place in the set decides where it may lie:

| Tiles | Piece | Mostly on | Beside a shore that runs along |
| --- | --- | --- | --- |
| 1 | Rock shelf with tide pools | Rocky coasts | X or Y |
| 2 | Rock shelf along the water | Rocky coasts | X |
| 3 | Rock shelf along the water | Rocky coasts | Y |
| 4 | Sea boulders | Rocky coasts and stony beaches | X or Y |
| 5 | Drift logs | Sand and stony beaches | X |
| 6 | Drift logs | Sand and stony beaches | Y |
| 7 | Log with its root plate | Sand and stony beaches | X or Y |
| 8 | Heap of kelp | Sand beaches | X or Y |
| 9 | Line of kelp | Sand beaches | X |
| 10 | Channel left by the tide | Sand beaches | X |
| 11 | Mussel rocks | Stony beaches and rocky coasts | X or Y |
| 12 | Whale bones | Sand beaches | X or Y |
| 13 to 99 | Any other piece | Sand and stony beaches | X or Y |

Where this set has twelve tiles and the control file holds [`[TileSet0107]`](/formats/theater-control/) as well, the generator takes the pieces of both as one list. Those of the second set are tide flats, runnels, jams of driftwood, shells, the posts of old piers, rocks with pools, stranded jellies, roots, dune grass, the stump of a sea stack and a line of foam. Pieces that close ground and large ones are no more frequent than with the twelve alone. Tide flats and runnels lie on sand beaches only, and roots only where the water is to the south of them, so not on a symmetric map. Two large tide flats, two equal jams, two of the great rock shelves or two sea stacks are never closer to each other than about forty cells.

On every map of the theater the pieces count as sand when [`ClearToSandLat`](/keys/cleartosandlat/) edges are worked out, so a sand cell beside a piece stays plain sand.
