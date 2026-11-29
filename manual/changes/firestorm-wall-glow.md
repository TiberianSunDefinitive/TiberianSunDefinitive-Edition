---
title: Smooth the Firestorm wall glow
category: fix
release: 0.2.38
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view the Firestorm wall's blue ground light no longer casts
per-cell shadows from the wall segments, which left square, brighter patches
beside the wall. Each segment's light is weaker, and the curtain of neighbouring
segments blends through a smooth window instead of stacking, so posts and rails
are no longer blown out to white and the wall stays blue along its length.
