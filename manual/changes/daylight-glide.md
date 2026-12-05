---
title: Dawn, dusk and weather light change smoothly
category: fix
release: 26.12.3
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The day and night cycle and the weather change the light of the map in small steps every 3 seconds of game time,
because the map's light is saved and checked game state. In the GPU world view each step used to show as a
small jump the wrong way (the picture overshot, because the height and local lights of the ground do not follow
the ambient), eased back over about a second, then a pause, so a dawn or a dusk pulsed. The picture now crosses
each step at an even rate until the next one lands, so the light changes in one smooth ramp. Sudden changes, such as a
mission trigger or a storm switching the light, are spread over the same 3 seconds instead of jumping. The
glide runs on game time: it stands still while the game is paused and follows the game speed. The lamps' night
strength and the shading of weather particles follow the same light. It changes only what is drawn; the map's
light and saves are unchanged.
