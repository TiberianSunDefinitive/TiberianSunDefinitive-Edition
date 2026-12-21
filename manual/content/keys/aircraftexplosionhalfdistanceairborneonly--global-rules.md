---
key: AircraftExplosionHalfDistanceAirborneOnly
scope: global-rules
summary: Restricts halving of explosion distance for aircraft to airborne aircraft.
see_also: [ExplosionEdgeInclusive, CellSpread]
when_omitted:
  kind: value
  value: "no"
---

Set under `[CombatDamage]`. When set to `yes`, explosion distance halving applies only to aircraft with `In_Air()` true, leaving landed aircraft at full distance. When omitted or `no`, every aircraft receives halved explosion distance.
