---
key: MineType
summary: "The land mine structure type the soldier lays by deploying."
when_omitted:
  kind: value
  value: "<none>"
---

The named type needs [`Landmine=yes`](/keys/landmine/), and the soldier needs a [`Mines`](/keys/mines/) count above zero. He lays the mine in his own cell, which must be level, open ground without a structure or a [creek](/formats/theater-control/#creeks). Only the Definitive rules use it.
