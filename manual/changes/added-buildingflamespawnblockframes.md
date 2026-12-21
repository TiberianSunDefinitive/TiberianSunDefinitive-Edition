---
title: Cooldown for repeated building damage-flame spawns
category: feature
release: 26.12.18
targets:
  - type: key
    id: BuildingFlameSpawnBlockFrames
    effect: added
---

`[CombatDamage]` accepts `BuildingFlameSpawnBlockFrames` (default `0`). When positive, a building that spawns damage flames at `RESULT_MAJOR` suppresses further damage-flame spawns for that many frames without advancing the random generator.
