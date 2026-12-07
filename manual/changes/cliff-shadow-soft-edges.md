---
title: Cliff and bridge cast shadow edges have a wider soft penumbra
category: fix
release: 26.12.4
targets:
- type: key
  id: SunShading
  effect: changed
---

With the GPU world view and `[Video] SunShading=` on (the "Sun shading" row), cast shadow edges from cliffs and elevated bridge spans now transition over a noticeably wider soft penumbra instead of a narrow band. Close cliffs and lower ledges keep a minimum world-space inner feather so short shadows stay smooth, while one-level-per-cell ramps remain cleanly lit at every hour. With the option off nothing changes; saves, replays, and network matches are unchanged.
