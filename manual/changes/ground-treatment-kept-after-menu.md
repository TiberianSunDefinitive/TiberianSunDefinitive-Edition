---
title: Keep the ground and water look on the first frame after a menu closes
category: fix
release: 26.12.1
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

When the pause menu, the options screen or any other screen over a running game closed, the first frame drawn afterwards showed the battlefield without the GPU world view's ground and water treatment: blended ground borders, ground shading and variation and the water layers were missing for one frame, so the ground visibly flicked. The frame was decided on the dimmed brightness of the screen that had just closed. It is now decided on the brightness it will be shown with. The ground's wind clock also no longer restarts when its clock steps back by part of a frame, which happens when a screen closes over a game that keeps running underneath. Only what is drawn changes.
