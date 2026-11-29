---
key: BoxSelectSkipsHarvesters
summary: Leaves harvesters and Weed Eaters out of a drag box or select-all-in-view that also holds another unit.
see_also: [UnitActionLines, ToolTips]
when_omitted:
  kind: value
  value: "yes"
---

A drag box and the select-view command pick every one of the player's units inside them. With this on, harvesters and Weed Eaters are left out when the box holds any other selectable unit, so an army dragged out of a base does not take the harvesters with it. A box that holds only harvesters selects them, and clicking or double-clicking a harvester selects it as before. Select-by-type keeps its own type, harvesters included.

The Interface options page carries the same switch as Box select skips harvesters, in `[Options]` of `sun.ini`. It only changes what the player's own selection does and has no effect on the game state.
