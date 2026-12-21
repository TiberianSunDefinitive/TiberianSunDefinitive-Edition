---
key: UnitGroupNumberOffset
summary: "Pixel offset for a unit control-group number when no pips are shown."
see_also: ["UnitWithPipGroupNumberOffset"]
when_omitted:
  kind: value
  value: "-4,-4"
---

Set in `[Pips]` of [UI.INI](/formats/ui-ini/) as `x,y` pixels relative to `bottomleft`. Also serves as the fallback for unknown object kinds. HD unit indicators add `(3,5)`.
