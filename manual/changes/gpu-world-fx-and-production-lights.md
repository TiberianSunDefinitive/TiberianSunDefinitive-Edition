---
title: World FX pass ordering, War Factory production light gating, and sprite lighting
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

Orders base world rendering before mutated and post FX passes, suppresses conflicting stationary Nod War Factory lamps while an active production animation is running, stops animating water effects while paused, applies cell lighting tints consistently to bridges, walls, veins, flora, and ground-layer animations, and dims power-plant panel glow adjacent to Tiberium under the Mutated look.
