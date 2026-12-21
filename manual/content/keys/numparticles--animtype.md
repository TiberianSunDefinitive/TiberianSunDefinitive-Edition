---
key: NumParticles
scope: animtype
summary: "Number of particles spawned at each animation Middle event."
when_omitted:
  kind: value
  value: "0"
---

Negative values clamp to `0`. Requires `SpawnsParticle` naming a gas, weakgas, or smoke particle type and an active `GasSystem`.
