---
key: SpawnsTiberiumRange
scope: terraintype
summary: "Maximum cell radius for a Tiberium-spawning terrain object."
when_omitted:
  kind: value
  value: "1"
---

Clamped to `[0, 32]`. While all spreader keys remain at their defaults, the terrain object runs the stock `Spread_Tiberium(true)` call with identical RNG usage.
