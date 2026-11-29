---
title: Sun shading on buildings, units and the ground
category: feature
release: 0.2.0
targets:
- type: key
  id: SunShading
  effect: added
- type: key
  id: SunShadingStrength
  effect: added
---

With the GPU world view on, the sun shades buildings, terrain objects, Tiberium, infantry, SHP units and craters by their baked material maps: relief turned toward the sun is a little brighter and relief turned away a little darker, while each sprite's average brightness and colours stay as painted. The sun comes from the same side as the light painted into the art, the painted shadows and the voxel units' lighting, and the ground relief follows it. It is weaker and cooler at night and on dark maps, weaker and bluer in storms, and takes the map's colour tint. `[Video] SunShading=` (default `yes`), also the row "Sun shading" on the Video options page, turns it off; `[Video] SunShadingStrength=` (default `1.0`, 0 to 2) scales it. The classic view ignores both.
