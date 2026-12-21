---
title: Added TiberiumModernQueues global rule
category: feature
release: 26.12.18
targets:
- type: key
  id: TiberiumModernQueues
  effect: added
---

Adds `[General] TiberiumModernQueues=` (default `no`) to enable randomized `0..10000` queue rebuild priorities, `Frame..Frame+49` requeue delays, dead growth and spread entry skipping without spending picks, and recyclable per-cell queue slots without mid-game resets. Omitted or `no` preserves existing Classic, CnCNet, and Definitive Tiberium passes and RNG draws.
