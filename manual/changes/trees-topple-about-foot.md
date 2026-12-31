---
title: Topple tree models about their own foot
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

A destroyed tree that is drawn as a 3D model now turns about the place its trunk stands at. Trees stand a few pixels in front of the point they are drawn at, so before this their foot slid sideways as they fell. Models that name no such place fall as they did. It changes only what is drawn.
