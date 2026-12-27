---
key: CrystalCliff
summary: Tile set holding the crystal cliff pieces.
see_also: [CliffSet, CrystalTile, ClearToCrystalLat]
when_omitted:
  kind: value
  value: "-1"
  note: The role stays unresolved, because no tile set number can match it, and the transition pass then reads the theater's first, fourth and fifth tiles as crystal-cliff halves.
---

Only half of a crystal cliff tile is crystal, and the pass that dresses crystal ground against clear ground knows which half. A neighboring cell counts as crystal when it carries the first piece on subtile `0` or `1`, the second piece on subtile `2` or above, the fifth piece on an even subtile, or the sixth piece on an odd one. On any other subtile of those four pieces, and on every other piece of the set, the neighbor counts as clear and the crystal cell beside it takes a transition edge from [`ClearToCrystalLat`](/keys/cleartocrystallat/) instead of staying solid. [Theater control files](/formats/theater-control/) explains how a `[General]` role is resolved to a live tile index.

Random map generation reads the role a second way. With Firestorm enabled on a mutated-biome map, the crystal deposit pass hangs a formation off a suitable cliff by placing the piece at this role plus `0`, `1`, `4` or `5`, and in the two places where it would pick an inside corner facing north-west or a lone north-west outside corner — six of its forty shapes between them — the cliff pass substitutes a crystal face for the ordinary one at a one-in-twenty chance.

:::caution[The crystal set has to come after the cliff set]
The substitution picks the crystal piece by its distance from [`CliffSet`](/keys/cliffset/). With the role unresolved, or with the crystal cliff set numbered before the cliff set, it leaves the cell without a cliff piece.
:::
