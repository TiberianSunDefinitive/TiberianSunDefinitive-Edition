---
title: Fine lines and outlines on 3D models are smooth
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Panel gaps, fine edges and silhouettes broke up into dark dots and stair steps on 3D models, especially while zooming. With anti-aliasing on, the outlines and fine lines of all 3D models — vehicles, aircraft, soldiers, structures, walls and gates — now stay smooth at every zoom and while zooming. The off-screen pictures for the models take up to about 1 GB of graphics memory at 3840x2160 where the card has room, and step down automatically to less memory where it does not. Turning anti-aliasing off restores the unsmoothed edges.
