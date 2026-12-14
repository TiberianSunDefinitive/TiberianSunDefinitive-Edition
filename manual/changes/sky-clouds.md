---
title: Thin high clouds drift over the battlefield
category: feature
release: 26.12.13
targets:
- type: key
  id: SkyClouds
  effect: added
---

In the GPU world view a thin layer of high cloud drifts between the camera and the battlefield. It is mostly see-through: soft wisps with open sky between them, stretched along the weather's wind and drifting downwind on the game clock, so they stop while the game is paused and follow the game speed. The layer moves a little faster than the ground when the view scrolls and grows faster than the ground with the camera zoom, so it reads as nearer to the eye. It is lit by the hour (warm at dusk, barely there at night) and gives way to overcast, rain, snow, dust storms, fog and the ion storm; on Mutated maps it is weaker and tinted. It is drawn over units, structures and effects, and under the shroud and everything the player reads: health bars, selection marks, order lines, text and the sidebar.

Options, Video, page 1, group World and Effects, row Sky clouds: `[Video] SkyClouds=` in `SUN.INI` is `Off`, `Faint` (default) or `Light`. With `Off`, or with the GPU world view off, the picture is exactly as before. Saves, replays and the simulation are untouched.
