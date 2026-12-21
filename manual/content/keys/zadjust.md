---
key: ZAdjust
summary: "Default depth offset for an animation type when the caller passes zero."
see_also: ["YSortAdjust"]
when_omitted:
  kind: value
  value: "0"
---

Set in an animation section of `ART.INI`. Applied at animation creation only when the creating code passes `zadjust == 0`; nonzero caller offsets take priority. Existing `ZAdjust` values remain intact across `Next` chains and save-game loads without re-applying the type default.

World coordinates and damage height are unaffected.
