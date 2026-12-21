---
key: SpawnReloadRate
scope: aircrafttype
label: Spawn reload delay
summary: Game frames a returning spawned aircraft spends docked before relaunch.
see_also: ["Spawns", "SpawnsNumber", "SpawnRegenRate"]
when_omitted:
  kind: value
  value: "200"
---

Read from the techno type's `RULES.INI` section. Controls how many game frames a docked spawn slot spends in `Reloading` before refilling ammunition and health and returning to `Idle`. Timers pause while the carrier is immobilized. Non-positive values fall back to `200` with a warning.

```ini title="rules.ini"
[CARRIER]
SpawnReloadRate=200
```
