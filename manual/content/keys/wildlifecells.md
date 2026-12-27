---
key: WildlifeCells
summary: "Cells of habitat for each creature the game places by itself."
see_also: [WildlifeMax, WildlifePack, "system:tiberium-wildlife"]
when_omitted:
  kind: value
  value: "0"
---

The number of creatures is the area of the type's [`Habitat`](/keys/habitat/) inside the playable part of the map divided by this figure, rounded down and limited by [`WildlifeMax`](/keys/wildlifemax/). A type with `0` is never placed, unless it has `WildBehavior=Drift`, which does not use the figure.
