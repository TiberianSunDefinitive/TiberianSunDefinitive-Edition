---
title: About a third less video memory in 4K matches
category: performance
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

A 4K match on a Tokyo map now peaks at about 6.9 GB of video memory instead of 10.6 GB, and one on a Pacific Northwest map at about 6.3 GB instead of 9.9 GB. System memory falls by about 1.6 GB and 2.9 GB on the same maps. The screen textures of all zoom stops share the same memory on graphics cards that support it, and other cards keep the earlier way. Ground pages are planned from what the map can show, neon sign sheets are stored compressed, wreck pieces load when a structure is hit, and pictures of things that are drawn as 3D models are no longer kept in memory. When video memory runs short, models that are out of sight are released first, and on cards with 12 GB or less the finest level of some secondary model textures is left out. Neon signs near the first view are ready when the match opens. Saves, replays and network matches are unchanged.
