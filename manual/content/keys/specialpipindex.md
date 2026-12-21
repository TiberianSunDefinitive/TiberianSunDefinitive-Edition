---
key: SpecialPipIndex
summary: "Frame index from PIPS.SHP drawn in the special insignia slot on an object."
see_also: ["PipScale", "MaxPips"]
when_omitted:
  kind: value
  value: "-1"
---

A non-negative integer selects a frame from `PIPS.SHP` to draw in the special insignia slot (where healers show the medic cross). Values outside the loaded shape count suppress drawing instead of reading past the frame list. Setting `-1` keeps default healer medic cross behavior without affecting healing logic, visibility checks or veterancy insignia.
