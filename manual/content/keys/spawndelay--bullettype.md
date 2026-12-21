---
key: SpawnDelay
scope: bullettype
summary: "Frame cadence between projectile trailer animations."
when_omitted:
  kind: value
  value: "3"
---

Read from `ART.INI`. Non-positive values fall back to `3`. Spawns a trailer when `Frame % SpawnDelay == 0`.
