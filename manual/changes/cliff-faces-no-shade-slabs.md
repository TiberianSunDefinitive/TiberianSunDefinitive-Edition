---
title: Cliff faces lose the dark slabs; their shade lies on the ground
category: fix
release: 26.12.3
targets:
- type: key
  id: SunShading
  effect: changed
---

With the GPU world view and `[Video] SunShading=` on (the "Sun shading" row), a cliff face is no longer coated dark just because it faces away from the sun. Snow and ice cliffs that run diagonally no longer show dark vertical slabs on every other step. A face is judged by the direction of the whole cliff line, not by each short wall of its staircase. A face the sun grazes from behind (an east face) keeps its painted light with only a little shade, eased further where the art is already painted dark. The shade a cliff makes is the shadow it casts on the ground, as before. In the snow theatre shadows keep a cool blue tint instead of turning grey. With the option off nothing changes.
