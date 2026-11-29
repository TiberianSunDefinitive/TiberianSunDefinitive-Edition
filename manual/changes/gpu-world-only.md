---
title: Draw the world only through the GPU world view
category: feature
release: 26.11.10
breaking: true
migration:
- Delete `GpuWorld` and `GpuPost` from the `[Video]` section of `sun.ini`, or leave them to be ignored. The GPU world view is always on.
targets:
- type: key
  id: GpuWorld
  effect: removed
---

The GPU world view is the only way the game draws the world. The GPU world view row on the video options page is gone, and so are the GPU VIEW ONLY labels on the rows that needed it. A graphics card or driver that cannot start the GPU renderer now gets one message and the game exits, where it used to fall back to the software view.

Benchmark runs use the same GPU view. `FrameChecksum` still logs the simulation checksums; the picture check is GPU frame images taken at set frames, compared by `tools\gpubench\compare_shots.py`.
