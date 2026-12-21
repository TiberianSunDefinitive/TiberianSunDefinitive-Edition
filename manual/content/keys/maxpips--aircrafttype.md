---
key: MaxPips
scope: aircrafttype
label: "Per-type pip row length"
summary: "Overrides the displayed pip row length for one object type."
see_also: ["PipScale", "PipWrap", "SpecialPipIndex"]
when_omitted:
  kind: inherited
  note: "Uses the matching [AudioVisual] MaxPips entry, or the building width cap for building Tiberium and Power rows."
---

Non-negative integers are clamped to `0` through `64`; negative values clear the per-type override. Ammo and passenger rows remain capped by `MaxAmmo` and `MaxPassengers` (and wrapped ammo weapons using [`PipWrap`](/keys/pipwrap/) keep `MaxAmmo`). On building `Tiberium` and `Power` rows, the override is clamped to the building's width cap. Display limits leave storage, ammo, passenger capacity and power values unchanged.
