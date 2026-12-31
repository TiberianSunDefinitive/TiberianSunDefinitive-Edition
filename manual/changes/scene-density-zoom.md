---
title: Light and effects as sharp as the zoomed picture
category: feature
release: 26.12.21
targets:
- type: key
  id: SceneDensity
  effect: added
- type: system
  id: gpu-world-view
  effect: changed
---

With the camera zoomed in, light, shadows, reflections, haze, weather, fog of war, the shroud's edge and the effects are now worked out for every pixel of the enlarged picture instead of once per map pixel. Light ends on the drawn edge of a wall, and flashes, sparks, smoke and cloaked units no longer show the map's pixels. Their size on the map is unchanged, and so is the picture at 1x. `[Video] SceneDensity=Map` in `SUN.INI` brings back the previous picture; `Full` is the default. Where the graphics memory does not allow the larger pictures, the game goes back to `Map` by itself and says so in the log.
