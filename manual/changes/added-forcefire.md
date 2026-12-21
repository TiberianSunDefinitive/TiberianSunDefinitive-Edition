---
title: Added ForceFire warhead permission key
category: feature
release: 26.12.18
targets:
- type: key
  id: ForceFire
  effect: added
---

Adds `ForceFire=` (and per-armor `ForceFire.<ArmorName>=` overrides) on warhead sections to control whether force-fire orders may target each armor type. Omitted entries default to `yes` (or the inherited `BaseArmor` / registry default), keeping stock warheads unchanged.
