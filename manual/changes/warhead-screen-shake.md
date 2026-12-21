---
title: Add presentation-only warhead screen shake keys
category: feature
release: 26.12.18
targets:
- type: key
  id: ShakeXlo
  effect: added
- type: key
  id: ShakeXhi
  effect: added
- type: key
  id: ShakeYlo
  effect: added
- type: key
  id: ShakeYhi
  effect: added
---

Warhead sections in `RULES.INI` accept optional `ShakeXlo=`, `ShakeXhi=`, `ShakeYlo=` and `ShakeYhi=` (default `0`). Projectile detonations trigger presentation-only shake through `DestructionShake` and `NonCriticalRandomNumber` without touching synchronized randomness or gameplay state.
