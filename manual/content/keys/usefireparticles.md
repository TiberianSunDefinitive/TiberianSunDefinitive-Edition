---
key: UseFireParticles
summary: Attacks with a stream of fire particles alongside the shot.
see_also: ["AttachedParticleSystem", "UseSparkParticles", "ROF"]
when_omitted:
  kind: value
  value: "no"
---

One system of the type named in [`AttachedParticleSystem=`](/keys/attachedparticlesystem/) is spawned at the muzzle and aimed at the target as the shot leaves. The projectile keeps its damage: [`Damage=`](/keys/damage/#scope-weapontype) is delivered on impact as usual and what the particles do is added on top of it, so a weapon whose particles do all the harm carries `Damage=0`.

```ini title="rules.ini"
[MyFlamer] ; example WeaponType
UseFireParticles=yes
AttachedParticleSystem=FireStreamSys ; a ParticleSystemType registered in [ParticleSystems]
ROF=30
```

The firer must stand still, and more than still: a vehicle and an infantry both refuse the shot while a destination is pending, whether or not they have started moving toward it. Neither of the object's weapons may fire again while the stream is alive, and the reload delay is exactly [`ROF`](/keys/rof/) — the house's rate of fire bias, the burst gaps and the random padding are all skipped — so the stream's own lifetime and `ROF` together set the firing rate. A structure with more than one round left waits a single frame instead, so only the effect's own lifetime paces it.

Assigning the object a target it cannot reach kills the stream at once: the system is removed the moment a new target is set that is out of range, which includes clearing the target altogether.

With no system named the shot leaves without a stream.
