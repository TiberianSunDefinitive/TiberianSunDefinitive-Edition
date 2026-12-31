---
title: A map opens when its 3D models are loaded
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In a campaign mission, a skirmish or a loaded game the loading screen now stays until the 3D models of everything on the map
are ready, for ten seconds at the most instead of two and a half. Before, large maps opened with voxel vehicles and flat
buildings that changed into models a moment later. In a network game the limit stays as it was.
