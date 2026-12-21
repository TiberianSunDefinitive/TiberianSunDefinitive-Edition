---
title: Allow burst weapons to play Report once per burst
category: feature
release: 26.12.18
targets:
- type: key
  id: SingleBurstReport
  effect: added
---

Adds `SingleBurstReport=` on weapon types so multi-shot bursts can play `Report=` only on the first shot of each burst while keeping the same projectiles, timing, recoil and muzzle effects. Omitting the key keeps `Report=` playing on every shot.
