---
title: The Armory's flag no longer carries two lights
category: fix
release: 26.12.13
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

At night the white waving flag on the civilian Armory (`CAARMR`) was taken for a lamp by the structure light finder, so two light points and a flare sat on the flag. Flags and banners are now never treated as lights. All structure flag and banner animations were checked; the Armory's was the only one affected.
