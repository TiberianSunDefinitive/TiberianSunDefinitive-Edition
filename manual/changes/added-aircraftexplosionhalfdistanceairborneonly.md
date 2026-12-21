---
title: Optional airborne-only aircraft explosion distance halving
category: feature
release: 26.12.18
targets:
  - type: key
    id: AircraftExplosionHalfDistanceAirborneOnly
    effect: added
---

`[CombatDamage]` accepts `AircraftExplosionHalfDistanceAirborneOnly` (default `no`). Setting it to `yes` halves explosion distance only for airborne aircraft, leaving landed aircraft at full distance.
