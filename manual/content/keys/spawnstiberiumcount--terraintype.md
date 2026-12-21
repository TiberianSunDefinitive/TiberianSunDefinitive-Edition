---
key: SpawnsTiberiumCount
scope: terraintype
summary: "Spread count or inclusive `min,max` range attempted per animation cycle."
when_omitted:
  kind: value
  value: "1"
---

Accepts a single integer or `min,max` pair rolled with the scenario random generator. Negative values clamp to `0` and inverted pairs swap.
