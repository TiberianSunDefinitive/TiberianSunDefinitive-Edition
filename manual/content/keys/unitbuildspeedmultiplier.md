---
key: UnitBuildSpeedMultiplier
summary: Scales vehicle production time for a house while this building is active and powered.
when_omitted:
  kind: value
  value: "1.0"
---

Multiplies the production time of vehicle (`UnitType`) builds for the owning house while this building is finished and powered. Each building's value is clamped to `[0.25, 4.0]`, and the combined product across all active buildings owned by the house is clamped to `[0.5, 2.0]`. Values below `1.0` speed up vehicle construction (for example, `0.75` reduces vehicle build time by 25%).
