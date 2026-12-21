---
key: Spawns
scope: aircrafttype
label: Aircraft spawner type
summary: AircraftType ID launched and managed by this techno object's spawner bay.
see_also: ["SpawnsNumber", "SpawnRegenRate", "SpawnReloadRate", "Spawner"]
when_omitted:
  kind: value
  value: "none"
---

Read from the techno type's `RULES.INI` section. Names the `AircraftType` created and launched by this unit or building when a `Spawner=yes` weapon fires. Requires a positive `SpawnsNumber=` to activate.

```ini title="rules.ini"
[CARRIER]
Spawns=HORNET
SpawnsNumber=3
```
