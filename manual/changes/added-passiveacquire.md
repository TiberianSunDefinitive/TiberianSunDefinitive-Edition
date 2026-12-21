---
title: Added PassiveAcquire warhead permission key
category: feature
release: 26.12.18
targets:
- type: key
  id: PassiveAcquire
  effect: added
---

Adds `PassiveAcquire=` (and per-armor `PassiveAcquire.<ArmorName>=` overrides) on warhead sections to control passive target acquisition per armor type. Omitted entries default to `yes` (or the inherited `BaseArmor` / registry default), keeping stock behavior unchanged.
