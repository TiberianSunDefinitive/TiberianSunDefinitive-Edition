---
title: Range rings and the selection box stay sharp when zoomed
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Range rings, support power areas, a radar scan's front and the selection box are drawn after the camera zoom, in lines as thin as at a zoom of one. They were drawn into the map's picture first, so that at a zoom of four a line was four pixels wide, and the corner of the selection box moved in steps of four pixels beside the mouse. What the box selects has not changed.
