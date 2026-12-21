---
key: UnitSpecialPipOffset
summary: "Pixel offset for a unit special pip relative to its pip origin."
see_also: ["SpecialPipIndex"]
when_omitted:
  kind: value
  value: "0,-8"
---

Set in `[Pips]` of [UI.INI](/formats/ui-ini/) as `x,y` pixels added to the unit pip origin (`bottomleft + (-5,0)`). Also serves as the fallback for unknown object kinds.
