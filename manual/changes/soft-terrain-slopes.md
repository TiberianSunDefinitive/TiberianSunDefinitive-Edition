---
title: Soften sloped ground and craters with a virtual terrain mesh
category: feature
release: 26.12.20
targets:
- type: system
  id: rendering
  effect: changed
- type: key
  id: SoftTerrain
  effect: added
---

Sloped terrain and blast craters in the GPU world view's true-colour look now render as a 4x4 sub-cell mesh with smooth normals and animated slump easing, while preserving stock ramp textures, contrast, sharp cliffs, and grass blades. Vehicles tilt slightly on steep slope lips, and grounded units and props follow the displaced surface.

The Soft terrain slopes row on Video page 1, stored in `[Video] SoftTerrain=` (default `yes`), turns it off. None of it touches the simulation, saves, replays, or multiplayer sync.
