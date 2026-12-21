---
key: ExplosionDamage
scope: animtype
summary: "Deals an unsourced explosion through Warhead at each Middle event."
when_omitted:
  kind: value
  value: "0"
---

Positive values call `Explosion_Damage` at the animation center with no source object at any height when `Warhead` is set. Zero or missing warhead skips the explosion.
