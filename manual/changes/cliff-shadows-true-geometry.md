---
title: Cliff shadows begin at the foot of the rock and fall on faces and water
category: fix
release: 26.12.1
targets:
- type: key
  id: SunShading
  effect: changed
---

With the GPU world view and `[Video] SunShading=` on (the "Sun shading" row), the shadow a cliff casts is now worked out from the cliff as the map has it: a wall on the border between a low and a high cell. The shadow begins on the foot line of the rock face and follows the outline of the cliff, a cliff line that runs across the cells casts one straight-edged shadow with no cell pattern, and ground on a slope or a second plateau takes the shadow at its own height. A rock face turned away from the sun is in shade, a face turned to it is lit, and a shadow that crosses a face climbs it. Water takes cliff shadows. The painted shadow of a unit or structure that stands in a cliff's shadow is weakened by as much as the cliff shades the ground under it, so that ground is not darkened twice; the weakening is one value for the whole painted shadow, so the part of it that reaches lit ground past the cliff shadow's edge is weakened as well. The rails and concrete of a bridge head keep their own light. Direction, darkness and length by hour and weather are as before; a four level cliff still shades about two cells at noon. With the option off nothing changes.
