---
title: Added RankedRandomStartPositions global rule
category: feature
release: 26.12.18
targets:
- type: key
  id: RankedRandomStartPositions
  effect: added
---

Adds `[General] RankedRandomStartPositions=` (default `no`) to switch missing multiplayer start generation to 20 farthest-distance tracked-ground candidates per start with a 20-failure stop rule and no padding beyond the requested player count. Omitted or `no` preserves existing start generation and RNG draws.
