---
key: Particle
summary: The particle system released where the warhead detonates.
see_also: [Webby, WebRadius, BehavesLike, HoldsWhat]
when_omitted:
  kind: value
  value: none
---

An ordinary blast creates a system of the named type at the impact and has it release one particle. A type whose [`BehavesLike=Gas`](/keys/behaveslike/#scope-particlesystemtype) is handled differently: no system is created for the blast, and the particle is released into the scenario's shared gas cloud instead. An ordinary system that [holds nothing](/keys/holdswhat/) releases nothing; on the gas path what is released comes from the shared cloud's own type, so the named type's `HoldsWhat` is not consulted at all.

```ini title="rules.ini"
[MyGasWH] ; example WarheadType
Particle=MyGasSys ; example ParticleSystemType
```

A [`Webby=yes`](/keys/webby/) warhead uses the setting on a different path: it releases one particle in every cell the web covers rather than one at the impact, and the gas substitution above is not made there. With no system named the web still covers those cells, and only the particles are missing.

A name no particle system declares is registered as a new system rather than refused.
