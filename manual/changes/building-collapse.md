---
title: Destroyed structures collapse into their footprint
category: feature
release: 26.12.1
targets:
- type: key
  id: BuildingCollapse
  effect: added
---

In the GPU world view a structure you see destroyed no longer vanishes between two frames. Its last picture, charred, sinks into
its footprint in narrow vertical strips, each starting a moment apart and falling faster and faster, while dust rolls out round
its base and billows off the falling top and dark pieces are thrown off it. Small structures drop quickly, wide ones give way in
the middle first, and tall ones lean to one side as they go. The dust settles after about five seconds.

The Building collapse row on the video options page, kept in `[Video] BuildingCollapse=` (default `yes`), turns it off. It
changes only what is drawn: the structure is removed, its survivors run and its footprint frees exactly when they did before.
