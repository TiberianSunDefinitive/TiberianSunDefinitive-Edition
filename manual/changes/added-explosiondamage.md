---
title: Animation Middle ExplosionDamage
category: feature
release: 26.12.18
targets:
  - type: key
    id: ExplosionDamage
    effect: added
---

Positive values call `Explosion_Damage` at the animation center with no source object at any height when `Warhead` is set. Zero or missing warhead skips the explosion.
