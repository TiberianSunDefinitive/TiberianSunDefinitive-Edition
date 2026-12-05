---
title: Snow waterfalls told apart from ice by hand-made masks
category: fix
release: 26.12.3
targets:
- type: key
  id: SunShading
  effect: changed
---

With the GPU world view and `[Video] SunShading=` on (the "Sun shading" row), the snow theatre's waterfalls, the lips where its rivers reach a fall and its water slopes now read a hand-made mask per tile that marks foam and falling water, open water, ice and rock. Running water there takes no rock face shade and takes cliff shadows lighter and softer, as the temperate falls do, while frozen falls and ice keep the rock's shade; the pool at the foot of a snow fall now takes the lighter shadow too. The snow cliff/water pieces paint frozen water, so they stay shaded as rock. Without the masks the snow theatre looks as before. With the option off nothing changes.
