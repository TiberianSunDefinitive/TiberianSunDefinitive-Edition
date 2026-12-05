---
title: Ground borders run on across slopes with no straight edges
category: fix
release: 26.12.3
targets:
- type: key
  id: BlendGround
  effect: changed
---

Grass, sand, rough, crystal and blue mold ground no longer end in straight lines along the cell edges where they meet a slope. With Blend ground tiles on, the GPU world view now draws every stock slope (the ramp set and the ramp edge fix-ups, in both theatres) from the same smoothed ground field as the flat ground beside it. The slope's own art is clear ground; where the field holds another ground, that ground's plain tile is drawn on the slope at the same density as on flat ground, one texel a pixel, so grass on a steep face is not stretched into vertical streaks; it lines up with the flat ground below the slope at its foot and with the flat ground above it at its top, the change between the two running as a ragged line across the slope's middle. It is lit by the slope's own light (its art's brightness against flat clear ground). The border between two grounds therefore runs on over the slope with the same soft, ragged edge as on flat ground, instead of stopping at the slope's edge or following the triangles of a mask laid per cell. The masks `alphslop01.png` to `alphslop20.png` and the `[SlopeGround]` section of `LATGEN.INI` are no longer read.

A slope that takes the ground round it on all but two edges at most still counts as that ground, so the flat pieces beside it join it. Any other slope lets the ground round it carry on over it, a band of slopes a few cells wide included. Beside a slope the flat ground's own painted picture gives way to the field over half a cell, so grass painted up to a slope's edge no longer stops there in a straight cut.

Only the picture changes: the map keeps its tiles, and the classic view and Blend ground tiles off draw as before.
