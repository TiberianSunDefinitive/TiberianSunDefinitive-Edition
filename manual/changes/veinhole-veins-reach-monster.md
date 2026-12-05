---
title: Veins grow right up to the veinhole monster
category: fix
release: 26.12.3
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The eight cells round a veinhole monster hold no vein overlay, because the monster's painted pit covers them, so the vein field
stopped at a bare ring of dirt round the monster's tentacles. In the GPU world view the pit ring now carries veins: tendrils run
out from the tentacles' tips and break up into the cracked vein mesh by the pit's rim, where the veins of the cells round it
begin. They take the ground's light, so they match the surrounding veins by day and at night. Under fog the pit shows its
painted art as before.
