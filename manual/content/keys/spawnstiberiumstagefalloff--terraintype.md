---
key: SpawnsTiberiumStageFalloff
scope: terraintype
summary: "Growth stage reduction applied per concentric ring outside the origin."
when_omitted:
  kind: value
  value: "0.0"
---

Used during non-scattered concentric-ring spreading. Non-finite or negative values reset to `0.0`. Each ring subtracts `falloff * ring` before flooring and clamping to `[0, FrameCount - 1]`.
