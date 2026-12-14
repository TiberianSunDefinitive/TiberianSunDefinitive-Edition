---
title: Contact shadows at cliff bases, walls and structures
category: feature
release: 26.12.14
targets:
- type: system
  id: gpu-world-view
  effect: changed
- type: key
  id: ContactShadows
  effect: added
---

In the GPU world view the ground darkens softly where it meets something taller: at the foot of a cliff, along both sides of a wall run and round the edge of a structure. Only the ground is darkened; units, structures, walls and trees keep their painted shading. Ramps and slopes are not darkened. Where a sun shadow already covers the ground it gets no darker, and the side a structure's painted shadow falls on is darkened less. The row "Contact shadows" under Lights and structures in the video options chooses Off, Low (the default) or High; it is kept as `[Video] ContactShadows=` in SUN.INI. With it off the ground looks as before. It replaces the older, weaker ambient darkening while it is on.
