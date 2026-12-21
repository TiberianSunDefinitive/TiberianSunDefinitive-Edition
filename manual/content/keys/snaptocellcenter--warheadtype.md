---
key: SnapToCellCenter
scope: warheadtype
summary: Centers explosion damage calculations on the impact cell while keeping visual positions intact.
see_also: [CellSpread, Volumetric]
when_omitted:
  kind: value
  value: "no"
---

When set to `yes`, `Explosion_Damage` snaps the `X` and `Y` coordinates used for collection, distance, and ground checks to the center of the impact cell while preserving `Z`. Visual impact effects keep the original detonation coordinate.
