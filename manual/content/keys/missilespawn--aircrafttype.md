---
key: MissileSpawn
scope: aircrafttype
label: Missile spawn aircraft
summary: Marks an aircraft type as a one-way spawned rocket or kamikaze missile.
see_also: ["Spawns", "SpawnsNumber", "SecondSpawnOffset"]
when_omitted:
  kind: value
  value: "no"
---

Read from the aircraft type's `RULES.INI` section. When `yes`, a spawner bay launches this type as a one-way kamikaze rocket using `RocketLocomotionClass` (`Locomotor=Rocket` or `{B7B49766-E576-11D3-9BD9-00104B972FE8}`), refuses launches while the carrier moves, tracks targets through `KamikazeTracker`, and detonates once on impact without returning to dock.

```ini title="rules.ini"
[V3MSL]
MissileSpawn=yes
Locomotor=Rocket
```
