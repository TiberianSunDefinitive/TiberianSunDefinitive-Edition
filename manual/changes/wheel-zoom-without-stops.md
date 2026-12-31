---
title: The mouse wheel zooms without stopping for a moment
category: fix
release: 26.12.21
targets:
- type: key
  id: CameraZoom
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
---

Zooming with the wheel could freeze the picture, for nearly two seconds the first time on a map. The game then read pictures it had not shown before, repacked the ground, and waited for the graphics driver to prepare the drawing of the new view. All of that is now done before the match starts or a little at a time, for the farthest view as well. New combinations the driver has to prepare are remembered for the next match. The glide itself no longer jolts or steps back. Single pictures can still take a little longer than the others.
