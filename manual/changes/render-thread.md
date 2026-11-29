---
title: Run the Direct3D renderer on its own thread
category: performance
release: 26.11.16
targets: []
---

With Direct3D 11 or 12 the graphics driver work of one frame (encoding the draw calls, waiting for the display) now runs on a separate render thread while the game prepares the next frame, so the game no longer stalls in the present call. The picture and the simulation are unchanged. `[Debug] RenderThread=no` in `SUN.INI` returns to the single-threaded renderer for comparison.
