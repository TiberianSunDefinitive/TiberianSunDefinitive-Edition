---
title: Wheeled ground vehicle locomotor with arc turns and curved cornering
category: feature
release: 26.12.5
targets:
  - type: key
    id: Locomotor
    effect: changed
  - type: system
    id: movement-and-terrain
    effect: changed
---

Adds `WheeledLocomotionClass` (`{4A58274B-9839-11D1-B709-00A024DDAFD1}`) for wheeled ground vehicles, replacing pivot-in-place turns with short three-point arc tracks and allowing vehicles to blend smoothly across curved track transitions around corners.
