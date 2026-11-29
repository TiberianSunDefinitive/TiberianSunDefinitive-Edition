---
title: No ridge or groove along the edges of blended ground
category: fix
release: 26.11.11
targets:
- type: key
  id: BlendGround
  effect: changed
---

With blended ground on, the borders between rough ground and the clear or sand
ground around it showed a bright ridge and a dark groove, as if the patch edges
were carved. The relief shading read the art's brightness as height, so a large
brightness step (the edge of a dark patch) was shaded as a steep slope, and the
shading also met itself in the middle of the blend band. Relief now fades out
where the art's brightness changes sharply and across the middle of a blend
band between two ground kinds, and comes back at full strength inside each
kind. The same applies to green, sand, rock, snow and crystal ground. Presentation
only.
