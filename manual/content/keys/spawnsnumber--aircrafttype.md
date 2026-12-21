---
key: SpawnsNumber
scope: aircrafttype
label: Spawner capacity
summary: Maximum number of spawned aircraft managed by this spawner bay (clamped to 32).
see_also: ["Spawns", "SpawnRegenRate", "SpawnReloadRate"]
when_omitted:
  kind: value
  value: "0"
---

Read from the techno type's `RULES.INI` section. Sets how many aircraft slots the spawner allocates when `Spawns=` names a valid `AircraftType`. Values above `32` are clamped to `32` with a warning, and non-positive values leave the spawner inactive.

```ini title="rules.ini"
[CARRIER]
Spawns=HORNET
SpawnsNumber=3
```
