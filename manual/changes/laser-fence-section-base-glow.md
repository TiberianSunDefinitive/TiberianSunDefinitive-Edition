---
title: Laser fence sections glow red on their striped base
category: fix
release: 26.12.14
targets:
- type: system
  id: gpu-world-view
  effect: changed
- type: system
  id: laser-fences
  effect: changed
---

In the GPU world view the red glow under a live laser fence section was drawn beneath the section's art, so the
hazard-striped base the beams stand on stayed dark and only a thin red line showed on the ground in front of it. The
beams' red now falls on the section's striped base as well, stronger at night and growing with the beam while a section
rises. The beams, the posts, the glow on the ground and the fence's rise are unchanged.
