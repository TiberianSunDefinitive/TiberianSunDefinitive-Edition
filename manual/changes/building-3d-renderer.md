---
title: Real-time GPU 3D building renderer
category: feature
release: 26.12.20
targets:
- type: key
  id: Building3D
  effect: added
---

Added a presentation-only real-time GPU 3D building renderer controlled by `[Video] Building3D` (on by default when HD artwork and the Modern HD GPU world view are active). It loads optional `HD\Buildings\buildings.ini` manifests and cooked `.TSM` meshes with four health stages, winter variants, night window emission maps, 3D garrison soldier overlays, 3D rubble meshes, 3D upgrade plugs, and articulated building animations. Classic F11 mode and `[Video] Building3D=no` keep the original 2D sprites unchanged.
