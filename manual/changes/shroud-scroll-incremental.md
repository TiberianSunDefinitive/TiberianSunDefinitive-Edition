---
title: Scrolling no longer repeats the whole shroud walk
category: internal
release: 26.11.15
targets: []
---

When the view scrolls by a few cells, the tactical pass now works out the shroud and fog frames only for the cells that came into the walked area, plus any cell whose flags changed. A jump, a zoom or resolution change, a map load and a reveal or shroud of the whole map still walk everything. The saved cell values and the picture are unchanged. `[Debug] ShroudWalkLegacy=yes` in `SUN.INI` keeps the full walk on every frame. Benchmark launches can add `[Benchmark] ScrollPath=yes` (with `ScrollSpeed=` in pixels per frame) to move the camera along a fixed path.
