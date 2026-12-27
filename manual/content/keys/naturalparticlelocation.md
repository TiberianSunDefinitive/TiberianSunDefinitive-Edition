---
key: NaturalParticleLocation
summary: Where a structure's continuous particle plume sits, relative to the structure.
see_also: [NaturalParticleSystem, DamageSmokeOffset, Cloakable]
when_omitted:
  kind: value
  value: 0,0,0
---

```ini title="rules.ini"
[MYSMOKESTACK] ; a BuildingType registered in [BuildingTypes]
NaturalParticleSystem=MYSTEAMSYS ; a ParticleSystemType registered in [ParticleSystems]
NaturalParticleLocation=0,-40,180 ; the chimney mouth
```

Three lepton components — X, Y and Z — added to the structure's own position to place its [`NaturalParticleSystem`](/keys/naturalparticlesystem/). Only a BuildingType reaches it.

The offset is also a switch. The plume is deleted when a cloaking structure turns fully transparent, and it is put back once the structure is visible again only where this offset is something other than `0,0,0`: at that value the rebuild is skipped and the structure stays plumeless for the rest of the match.

:::note[A value with fewer than three components reads as the default]
`NaturalParticleLocation=0,-40` is short of the three components a location needs, so the key reads as its default and the debug log records the line; [INI syntax](/formats/ini-syntax/#malformed-values) has the rule.
:::
