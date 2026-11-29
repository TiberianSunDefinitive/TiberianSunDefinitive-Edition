---
title: Cliff and ridge shadows follow the time of day
category: feature
release: 26.11.19
targets:
- type: key
  id: SunShading
  effect: changed
---

With the GPU world view on, the day-night clock running and `[Video] SunShading=` on (the "Sun shading" row), the shadows that cliffs and ridges throw on the ground now change with the hour and the weather as unit and building shadows do: longer toward dawn and dusk, lighter at night, under cloud and in storms. At midday the ground looks as before. Units, infantry, aircraft and structures standing in such a shadow are darkened by it. Maps and modes with a fixed time of day, and the option off, keep the fixed shadows.
