---
key: UseSlopes
scope: tiberium
summary: "Enables eight consecutive slope overlays immediately after the flat variety run."
when_omitted:
  kind: inherited
  note: "Uses the slope setting selected by the Image= preset."
---

When `yes` and eight overlay slots remain after `Overlay` plus `Variety`, sets `RampVariety` to `8`. Otherwise sets `RampVariety` to `0` so the type grows on flat ground only.
