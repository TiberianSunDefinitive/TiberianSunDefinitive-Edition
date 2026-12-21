---
key: SpawnRegenRate
scope: aircrafttype
label: Spawn regeneration delay
summary: Game frames required to rebuild a destroyed spawned aircraft.
see_also: ["Spawns", "SpawnsNumber", "SpawnReloadRate"]
when_omitted:
  kind: value
  value: "400"
---

Read from the techno type's `RULES.INI` section. Controls how many game frames elapse before a destroyed spawn slot returns to `Idle` and becomes ready to launch again. Timers pause while the carrier is immobilized. Non-positive values fall back to `400` with a warning.

```ini title="rules.ini"
[CARRIER]
SpawnRegenRate=400
```
