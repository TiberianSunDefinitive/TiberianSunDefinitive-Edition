---
title: An explosion's shockwave is sized by the hit that made it
category: fix
release: 26.12.15
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view the shockwave of a shell or missile hit took its size from the explosion art alone. The AP and RPG warheads use wide, flat splash art, so a Titan shell drew a shockwave almost as large as an artillery shell's and an RPG tower hit drew a larger one. A projectile hit's shockwave now follows the hit's damage and how far its warhead spreads it (damage x Spread, Spread counted up to 4): light hits such as the Titan, the Mammoth tank and the RPG tower draw a small, low, faint ring (reaching about 70 screen pixels from the blast in place of 100 to 180), and heavy hits such as artillery and bombs keep their size. Hits in between, such as the cluster missile's, lie between. The shockwaves of destroyed units and structures, demolition charges, crashes, ion storm strikes and the Ion Cannon are unchanged.
