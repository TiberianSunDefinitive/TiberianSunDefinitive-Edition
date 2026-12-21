---
title: Added Retaliate warhead permission key
category: feature
release: 26.12.18
targets:
- type: key
  id: Retaliate
  scope: warheadtype
  effect: added
---

Adds `Retaliate=` (and per-armor `Retaliate.<ArmorName>=` overrides) on warhead sections to control whether units retaliate using that warhead against each armor type. Omitted entries default to `yes` (or the inherited `BaseArmor` / registry default), preserving stock retaliation rules.
