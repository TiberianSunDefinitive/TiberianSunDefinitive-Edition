---
key: BuildingFlameSpawnBlockFrames
scope: global-rules
summary: Blocks repeated building damage-flame spawns for this many frames after a flame spawns.
when_omitted:
  kind: value
  value: "0"
---

Set under `[CombatDamage]`. Negative values are clamped to `0`. When greater than `0`, a building that spawns damage flames while crossing `RESULT_MAJOR` ignores damage-flame spawning until that many frames have elapsed, without advancing the random generator. Crossings that spawn no flame do not start or extend the interval. Destruction flames and smoke are unaffected.
