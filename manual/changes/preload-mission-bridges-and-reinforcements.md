---
title: Campaign missions preload bridges, tunnels, debris, and scripted reinforcements
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Campaign missions with 3D models enabled now preload the map's bridges, tunnels, voxel debris, and scripted TaskForce vehicles, infantry, and deployables before play starts, and restore low-bridge model lists when loading a saved game. During play, damaged buildings and vehicles stream their next damage stage while graphics memory and queue headroom allow, and larger-VRAM cards also preload damaged walls and rubble at mission start so camera pans and reinforcements no longer hitch mid-mission.
