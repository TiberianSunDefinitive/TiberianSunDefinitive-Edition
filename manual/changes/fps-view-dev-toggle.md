---
title: First-person view prototype behind Developer mode
category: feature
release: 26.12.22
targets:
- type: system
  id: developer-mode
  effect: changed
- type: system
  id: rendering
  effect: changed
- type: command
  id: ToggleFpsView
  effect: added
- type: key
  id: FpsView
  effect: added
---

Adds an experimental GPU first-person view prototype (unit POV and free-roam camera modes with sky, terrain, mesh, Tiberium, and billboard shaders) strictly gated behind `Developer=yes` and `[Developer] FpsView=yes`. When `Developer=no`, the toggle and camera mode remain disabled and normal tactical play is unchanged.
