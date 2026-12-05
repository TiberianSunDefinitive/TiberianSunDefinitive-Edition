---
title: Let the night light limits follow the base
category: fix
release: 26.12.1
targets: []
---

A very large lit base lost lights without a trace: with 736 active Firestorm wall sections round 196 powered structures at 3840 x 2160 the light pass was asked for 10,656 lights a frame and took 7,168, and the ones added last, the Tiberium fields' light, were the ones left out. The light list, the per-tile lists, the glow list and the light data texture now grow with what a frame holds, and the bounds that remain stand 16 times higher or more (131,072 lights a frame, 4,096 a tile, 32,768 structures, 65,536 glows, spill lights and shadow casters). The same scene now draws all 11,886 lights, with every counter of the debug log line `[GPULIGHT_LOSS]` at 0.
