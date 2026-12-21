---
key: SpawnsTiberiumStage
scope: terraintype
summary: "Growth stage or inclusive `min,max` range for Tiberium spawned by this terrain object."
when_omitted:
  kind: value
  value: "5"
---

Accepts a single integer or `min,max` pair. Negative values clamp to `0`, inverted pairs swap, and final stages clamp to `[0, FrameCount - 1]`.
