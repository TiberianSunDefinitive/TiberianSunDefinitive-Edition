---
title: Attack Cycle missiles hit aircraft
category: balance
release: 0.2.39
targets:
- type: system
  id: target-selection
  effect: changed
---

Under the Definitive ruleset, the Nod Attack Cycle (`BIKE`) fires its missile at aircraft, including jumpjet infantry in flight, on its own and on a manual attack order. In the stock rules its missile used the shared `HeatSeeker` projectile, which only hits ground targets, so only an elite cycle (`HoverMissile`) could answer air units. `YRPARITY.INI` now gives `[BikeMissile]` its own projectile, `BikeSeeker`, with `AA=yes` and `AG=yes`. Damage, range and rate of fire are unchanged, and other weapons that use `HeatSeeker` still cannot hit aircraft.
