---
title: Smooth motion and fades at every game speed
category: fix
release: 26.12.2
targets:
- type: system
  id: gpu-world-view
  effect: changed
- type: key
  id: SmoothStructureAnims
  effect: changed
---

Movement, turning, walking legs and the soft effect fades now look the same at every game speed. At the fastest speeds a high-resolution frame (for example 3840x2160) can take longer to draw than a game tick, so each frame used to show the newest tick: the picture jumped one tick on one frame and two on the next, and fades showed no in-between at all. The picture now runs on its own steady clock a tick or two behind the game, moves on by the same amount every frame and keeps the cross-fades and stride smoothing working, as it already did at the slower speeds. At the slower speeds nothing changes. The game itself, its speed, saves and online play are unchanged; the Classic look draws the newest tick as before.
