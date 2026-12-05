---
title: Laser fence glow stays behind what stands south of it
category: fix
release: 26.12.0
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The laser fence's beam, its halo, its sparks and the glow round its posts were drawn over units and structures standing up to two cells south of the fence, because the part of the glow below the beam was placed in depth as if it lay on the ground in front of the fence. These effects now stand upright over the fence, so whatever stands in front of the fence covers them. The Firestorm generator's coil glow, tip lights and halo had the same fault and stand upright too. Other glow effects round a raised point (muzzle flashes, explosions, smoke) were checked and are short-lived or small; they are unchanged.
