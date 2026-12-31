---
key: UnitIndicatorStyle
scope: client-settings
label: "Selected units"
see_also: []
when_omitted:
  kind: value
  value: "0"
---

Read from `[Options]` in `sun.ini`. It chooses how selected units are marked: `0` Classic, corner brackets; `1` Ring, a ring on the ground; `2` Arrow, a small arrow above the unit; `3` Outline, a line around its shape. Values outside this range take the nearest of them. It works only while the HD unit indicators are on; without them the look is Classic. The options row "Selected units" (Interface, Units) writes it back. It changes only what is drawn.
