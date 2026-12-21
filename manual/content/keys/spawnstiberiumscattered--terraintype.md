---
key: SpawnsTiberiumScattered
scope: terraintype
summary: "Scatters spawned Tiberium across eligible disc cells instead of concentric rings."
when_omitted:
  kind: value
  value: "no"
---

When `yes`, picks eligible cells inside `SpawnsTiberiumRange` uniformly using the scenario random generator. When `no`, spreads outward in shuffled concentric rings with `SpawnsTiberiumStageFalloff`.
