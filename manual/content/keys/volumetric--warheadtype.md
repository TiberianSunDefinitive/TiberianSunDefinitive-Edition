---
key: Volumetric
scope: warheadtype
summary: Allows ground-level and below-ground explosions to collect airborne targets.
see_also: [SnapToCellCenter, CellSpread]
when_omitted:
  kind: value
  value: "no"
---

When set to `yes`, `Explosion_Damage` runs airborne object collection even when the blast `Z` is at or below local ground height. Normal eligibility, distance scaling, and radius checks still apply after collection.
