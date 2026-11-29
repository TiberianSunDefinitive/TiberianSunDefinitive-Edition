---
title: Developer page for shader effect strength
category: feature
release: 0.2.10
targets:
- type: key
  id: Developer
  effect: added
---

With `[Debug] Developer=yes` in `SUN.INI`, the options screen gains a DEVELOPER page. It holds a slider from 0% to
200% for each group of GPU world view effects (sun shading, structure lights, vehicle lights, light-cast shadows,
material relief, bloom and glow, fire glow, Tiberium glow, water, tracers and impacts, weather and fog, shroud
softness) and for how often idle vehicle animations start. 100% is the shipped look. Changes show at once and are
saved under `[Developer]`. The page also switches the renderer's frame stats overlay and resets every slider to
100%. The values apply only while `Developer=yes`; they change nothing in the simulation, saves or network play.
