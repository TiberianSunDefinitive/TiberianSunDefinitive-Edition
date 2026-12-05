---
title: Mist and gas banks keep their size under the camera zoom and lose their hard edges
category: fix
release: 26.12.3
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view the low banks of ground mist, valley mist, ice fog and Tiberium gas were sized by the
height of the drawn view, which the camera zoom shrinks: zoomed out they were about 1.7 times larger on the
ground than at full zoom in. They now have one size on the ground at every zoom and screen size, and a zoomed
view holds as many of them per area of ground as the whole one.

Tiberium gas was cut along a straight line through every puff, and at cliffs, buildings and units, because the
whole puff was tested against the depth of its centre. Every bank now follows the ground it lies on and thins out
softly where raised ground, a cliff, a building or a unit stands up out of it, so units stand in the mist with
their feet hidden. A bank no longer vanishes whole when its centre passes under the shroud, appears at full
strength when the view fills, or is dropped while part of it is still on screen: it fades in and out. Each puff
also fades to nothing well inside its quad. It changes only what is drawn.
