---
title: Zoom-stable terrain/water mirrors and shroud/zoom-invariant atmospheric particles
category: fix
release: 26.12.7
targets:
  - type: system
    id: gpu-world-view
    effect: changed
  - type: system
    id: observers
    effect: changed
---

Stabilizes GPU reflections and atmospheric particle density across camera zoom and shroud coverage:

- **Zoom-stable reflections**: keeps mirror copies active across view-dimension changes and camera zoom transitions via conservative block bounds (`GpuTerrain_Mirror_Near_In_Blocks`) and scales the reflection top-edge viewport fade inversely with zoom (`GpuWater_Reflect_Top_Fade`, `u_wfRefl6.y` in `fs_waterfx.sc`).
- **Shroud- and zoom-invariant particles**: introduces `Clustered_Share`, `Clustered_Layer_Wanted`, and `Zoomed_Atmo_Bounds` (`atmosphere.h`, `ion.cpp`, `tactical.cpp`) so clustered particles (Tiberium/flora spores, mist, and gas) scale to revealed world cells and zoomed spawn/cull margins rather than thinning under partial shroud or stranding offscreen when zoomed in.
