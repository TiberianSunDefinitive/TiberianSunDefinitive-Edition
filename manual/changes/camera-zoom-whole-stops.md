---
title: Camera zoom rests on whole factors
category: feature
release: 26.12.17
targets:
- type: key
  id: CameraZoom
  effect: changed
---

The mouse wheel and the zoom keys now move the camera zoom between 1x, 2x, 3x and 4x, where the battlefield is shown with square, unblended pixels. The view glides from one to the next, keeps its speed when the wheel is turned further on the way, and no longer leaps ahead when a frame takes long to draw. A fine wheel or touchpad adds up to whole steps. `[Options] CameraZoomStart` can still start a match at 1.25x or 1.5x; the first step from there lands on 1x or 2x.
