---
title: Skip the per-cell shroud walk on frames that do not change it
category: internal
release: 26.11.13
targets: []
---

With the GPU drawing the shroud, the tactical pass still worked out the shroud and fog frame of every visible cell on every frame, about 4 ms of CPU time on a large map at 4K. It now does that only when a mapped, visible or fog flag changes, when the view scrolls or when terrain changes, and then only for the cells involved where it can. The values saved with each cell and the picture are unchanged. Frames that use the CPU world (fades and compare frames) keep the full walk. `[Debug] ShroudWalkLegacy=yes` in `SUN.INI` brings the full walk back on every frame for comparison.
