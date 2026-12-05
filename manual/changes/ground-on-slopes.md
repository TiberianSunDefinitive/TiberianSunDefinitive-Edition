---
title: Lay the ground round a slope on the slope
category: feature
release: 26.12.2
targets:
- type: key
  id: BlendGround
  effect: changed
---

A sand, grass or rough patch used to stop at the foot and the top of every slope: the stock slopes are all drawn as clear ground. With Blend ground tiles on, the GPU world view of the temperate theatre now draws a stock slope (and a stock ramp edge fix-up) with the ground most of its four neighbours hold, laid on the slope's art and lit as the slope is lit. Where only some neighbours hold that ground, a mask decides which part of the slope takes it: the slope masks `alphslop01.png` to `alphslop20.png` (one for each slope, the example split of the owner's drawing) and, for the other neighbour cases, the flat `alphlat` masks carried onto the slope's shape. The blend round the slope carries that ground on up to it.

Only the picture changes: the map keeps its tiles, and the classic view and Blend ground tiles off draw as before. The section `[SlopeGround]` of `LATGEN.INI` names the masks; removing it lays no ground on slopes. A slope a map maker placed from a slope set is drawn as placed.
