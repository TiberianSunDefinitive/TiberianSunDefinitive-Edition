---
key: BoxSelectSkipsHarvesters
summary: Leaves harvesters and Weed Eaters out of a drag box that also holds another unit.
see_also: [FilterBandBoxSelection, FilterFromBandBoxSelection, UnitActionLines, ToolTips]
when_omitted:
  kind: value
  value: "yes"
---

With this on, drag-box selection leaves harvesters and Weed Eaters out when the box also holds another selectable unit, so an army dragged out of a base does not take the harvesters with it. It uses the same rules as [`FilterBandBoxSelection`](/keys/filterbandboxselection/): a fresh box of harvesters alone selects them, an additive (Shift) box adds harvesters only if the current selection already holds a filtered object, and holding Alt bypasses the filter for that drag.

Clicking or double-clicking a harvester selects it as before, select-by-type keeps its own type, and `SelectView` is unchanged.

The Controls options page carries the same switch as Box select skips harvesters, in `[Options]` of `sun.ini`. It only changes what the player's own selection does and has no effect on the game state.
