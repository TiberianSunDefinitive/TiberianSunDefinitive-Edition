---
title: Cliffs cast their shadow from their height
category: feature
release: 26.12.0
targets:
- type: key
  id: SunShading
  effect: changed
---

With the GPU world view and `[Video] SunShading=` on (the "Sun shading" row), the shadow of a cliff or ridge is cast from the height of the ground instead of drawn from the fixed cliff shadow pictures. It follows the cliff line, has a soft edge that widens away from the cliff, falls in the same direction as unit and building shadows, and takes the same darkness and length from the hour and the weather: half the light at noon, lighter at night, under cloud and in storms, longer toward dawn and dusk. A four level cliff shades a little over two cells, as the old pictures did. Units, infantry, aircraft and structures inside the shadow are darkened by it. This now applies on every map, not only on maps with the day clock. With the option off the fixed pictures are drawn as before. Ramp shadows are unchanged.
