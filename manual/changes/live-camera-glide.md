---
title: A clearer view while zooming
category: fix
release: 26.12.21
targets:
- type: key
  id: CameraZoom
  effect: changed
---

While the camera zooms, the battlefield is drawn at the steps it passes, with an extra one at 1.5x. Moving aircraft and message panels no longer leave a second image behind, the ground no longer opens into a blocky border, and fine details stay visible to the end of the movement. Each step of the mouse wheel still ends at a whole zoom level, where the selected zoom filter applies.
