---
title: Projectile SpawnDelay trailer interval
category: feature
release: 26.12.18
targets:
  - type: key
    id: SpawnDelay
    effect: added
---

Read from `ART.INI`. Non-positive values fall back to `3`. Spawns a trailer when `Frame % SpawnDelay == 0`.
