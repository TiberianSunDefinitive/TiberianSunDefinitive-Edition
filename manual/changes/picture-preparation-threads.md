---
title: Prepare the picture on several processor threads
category: performance
release: 26.12.2
targets: []
---

Before each frame the game walks the map cells in view several times to work out the ground, the overlays, the tile shadows and the Tiberium light. These walks took about two thirds of the game thread's time at 3840 x 2160 while the render thread waited for them. The walks now skip work the GPU world view never used, and up to eight worker threads share what is left: they read the cells in row bands, and the game thread joins their results in the old order. In the test scene a frame at 3840 x 2160 takes 4.8 ms instead of 8.4 ms by day and 6.4 ms instead of 9.5 ms at night, and late in an eight-player match it takes about 8.9 ms instead of 12.5 ms. The picture and the simulation are unchanged. `[Debug] RenderJobs=no` in `SUN.INI` keeps all of it on the game thread for comparison.
