---
title: LAT edges, waterfall shadows, waves, snow tunnels, and SEISMIC basin height
category: fix
release: 26.12.5
targets:
  - type: system
    id: gpu-world-view
    effect: changed
  - type: system
    id: rendering
    effect: changed
---

Refines LAT terrain edge and slope blending around water shores with two-cell coastal water dilation, fixes waterfall mist direction/height, waterfall self-shadowing, wave rendering, and snow tunnel skirt blending, and patches `SEISMIC.MAP` so the sunken upper-plateau basin behind its dual waterfalls matches the surrounding plateau height.
