---
title: Playable map edge fades smoothly to black along the straight cut line
category: fix
release: 26.11.27
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The GPU world view map mask now fades world pixels smoothly to black across `48` horizontal and `24` vertical pixels inside the straight playable edge box while leaving everything outside the edge box black with no jagged tile teeth.
