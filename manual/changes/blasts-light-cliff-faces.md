---
title: Explosions light the cliff face beside them
category: fix
release: 26.12.3
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view an explosion at the foot of a cliff lit the ground up to the cliff's edge in a sharp cell-shaped line and left the rock face dark, because the face was taken to be a cell further back, inside the cliff. The face is now lit where it stands, and the flash of a blast reaches up a wall further than before, so the rock beside a blast catches its light.
