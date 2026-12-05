---
title: Take back the frame time the raised effect limits cost
category: performance
release: 26.12.0
targets: []
---

With the effect limits raised four times, a 3840 x 2160 view drew about 9 percent fewer frames a second and held 600 MB more GPU memory, in scenes that used none of the new room. The weather layer no longer rebuilds its map of visible ground while only Tiberium spores are in the air, the particle pools are walked only as far as they are in use, and the test for Firestorm crystal cliffs is kept per tile type. The sprite colour tables start at 17 MB a colour mode and grow with the tables in use (they were 268 MB each). Nothing drawn changes and no limit is lower.
