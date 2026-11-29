---
title: The GPU movie parity check now sees each frame it draws
category: fix
release: 26.11.19
targets: []
---

The hidden `[Debug] MovieParity=yes` check read the GPU picture back one frame late, so it reported every frame of every movie as different. It now compares the frame it just drew and reports no differences on the movies tried. `[Debug] MovieParityExit=yes` ends the game after the first checked movie, and `[Debug] MovieParityPlay=` with a list of movie names checks those movies at start-up instead of playing the startup movies. Movie playback is unchanged. Since 26.11.17 the screen copies used by the flash light resolve and the heat haze ran one draw pass late; they run in their original place again.
