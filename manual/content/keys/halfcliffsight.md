---
key: HalfCliffSight
summary: Share of the ground hidden by a full cliff that a looker below still sees at a half cliff.
see_also: [HalfCliffSet, HalfCliffRamps, RevealByHeight, Sight]
when_omitted:
  kind: value
  value: "50"
---

```ini title="rules.ini"
[General]
HalfCliffSight=50
```

A percentage from `0` to `100`. Under [`RevealByHeight`](/keys/revealbyheight/) a looker reveals ground up to three levels above itself and none that stands four levels above, so the top of a full cliff stays hidden from its foot and the top of a half cliff, two levels up, does not. At a full cliff a looker below therefore loses everything from the top edge to the end of its sight. This key sets how much of that stays in sight at a half cliff.

The edge is the first cell two or more levels up on the straight line from the looker, once that line has met a rock cell of [`HalfCliffSet`](/keys/halfcliffset/) or [`HalfCliffRamps`](/keys/halfclifframps/). The cells from the edge to the end of the sight range are what a full cliff would hide, and this percentage of them, counted outward from the edge, is revealed. The hidden part is rounded down to whole cells. At the default a looker with a sight of 8 and the edge 3 cells away sees 3 of the 6 cells on top; standing back with the edge 6 cells away it sees 2 of 3. The face is seen at the full range, as a full cliff's face is.

`100` leaves the stock rule and `0` hides all ground above a half cliff face from below, as a full cliff does. Ground reached over a plain slope, with no half cliff rock on the line, is seen as before, and so is everything on a map that holds neither set. Full cliffs keep blocking as they do. The rule takes part only where `RevealByHeight` does, and like it only decides what the local player's shroud opens.
