---
title: Stop the move-order ripple turning into fire
category: fix
release: 0.2.38
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The fire-effect size cache is cleared with the other effect caches when a scenario starts, so a move-order ripple can no longer be drawn as a ground fire after a map change.
