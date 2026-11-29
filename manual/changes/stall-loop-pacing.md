---
title: Stop a stalled network game from using a whole processor core
category: fix
release: 26.11.5
targets: []
---

While a network game waits for another player's packets, the game redrew the map as fast as it could without ever resting, which kept one processor core and the graphics card fully busy. It now draws at the configured render rate and sleeps between passes, as the ordinary frame wait does. The wait itself, and what it waits for, are unchanged.
