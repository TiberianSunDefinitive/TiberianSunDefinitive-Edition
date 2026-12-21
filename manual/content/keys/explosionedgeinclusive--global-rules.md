---
key: ExplosionEdgeInclusive
scope: global-rules
summary: Includes targets sitting exactly on the blast radius edge under legacy Spread.
see_also: [AircraftExplosionHalfDistanceAirborneOnly, CellSpread]
when_omitted:
  kind: value
  value: "no"
---

Set under `[CombatDamage]`. When set to `yes`, legacy `Spread` explosions accept `distance <= range` instead of `distance < range`. `CellSpread` explosions always use `distance <= range`.
