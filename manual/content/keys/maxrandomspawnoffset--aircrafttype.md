---
key: MaxRandomSpawnOffset
scope: aircrafttype
label: Max random spawn offset
summary: Maximum random X/Y lepton offset applied to spawned aircraft launch positions.
see_also: ["Spawns", "SpawnsNumber"]
when_omitted:
  kind: value
  value: "0"
---

Read from the techno type's `RULES.INI` section. When positive, each launch offsets the aircraft position within `[-N, +N]` leptons on X and Y. Negative values clamp to `0` with a warning.

```ini title="rules.ini"
[CARRIER]
MaxRandomSpawnOffset=64
```
