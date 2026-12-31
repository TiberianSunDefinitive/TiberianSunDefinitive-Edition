---
title: Overlapping shadows keep the same shade
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Buildings, bridge spans, ground units and aircraft cast shadows in the same direction. Where their shadows meet on the same ground, the overlap stays as dark as the rest of the shadow. Dark rectangles no longer appear on the floor as a Mobile Construction Vehicle or Mobile War Factory unfolds.
