---
title: Scrolling during or right after a camera zoom no longer snaps the view
category: fix
release: 26.12.0
targets:
- type: key
  id: CameraZoom
  effect: changed
---

Scrolling while the camera zoom is still easing now moves the view at once instead of being held back until the zoom settles, and the view no longer jumps when the zoom settles near a map edge. A right-button scroll drag is measured on the screen, so a zoom during the drag no longer changes its pull while the hand is still.
