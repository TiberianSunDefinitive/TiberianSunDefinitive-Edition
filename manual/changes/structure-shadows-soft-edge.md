---
title: Structure shadows have a soft edge
category: feature
release: 26.12.0
targets:
- type: key
  id: SunShading
  effect: changed
---

With the GPU world view and `[Video] SunShading=` on (the "Sun shading" row), the shadow of a structure is drawn as a cast shadow, like the cliffs': sharp where it leaves the structure and softer the farther it runs, up to 4.5 pixels of the art. Its outline, direction, darkness and length by hour and weather are unchanged, and a structure remembered under fog is drawn the same way. With the option off the shadow keeps its hard edge.
