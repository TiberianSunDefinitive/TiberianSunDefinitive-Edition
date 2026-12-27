---
key: DryRiverSet
summary: Fourteen-tile set of the bed of a river without water.
see_also: [DryShoreSet, WaterSet]
when_omitted:
  kind: value
  value: "-1"
  note: The theater has no dry rivers. Every river of a generated map holds water.
---

The random map generator exchanges the [`WaterSet`](/keys/waterset/) tiles of a dry river for this set, together with its shore tiles for [`DryShoreSet`](/keys/dryshoreset/). A tile's place in the set decides how it is used:

| Tiles | Cells | Use |
| --- | --- | --- |
| 1 to 6 | 2 by 2 | The bed. The blocks lie on even cell coordinates, any beside any |
| 7 and 8 | 2 by 2 | A block with stones, laid rarely and never where its rock would close the bed |
| 9 to 13 | 1 | What the blocks leave over at the sides of the river |
| 14 | | Not laid by the generator |

The bed is ground like any other: units drive on it, and with [`AllowTiberium=true`](/keys/allowtiberium/) a Tiberium field grows into it. The set is used only when `DryShoreSet` is whole as well.
