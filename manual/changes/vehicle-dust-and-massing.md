---
title: Unify vehicle movement dust, dusk and night shading, and convoy massing
category: fix
release: 26.12.20
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view, moving ground vehicles no longer stack un-occluded legacy dust ellipses over shader dust plumes or foreground bridges and cliffs, and off-screen vehicles no longer consume the active dust and exhaust pools. Vehicle dust now respects fixed-point `Speed=` scaling, excludes cloaked vehicles, trains, visceroids, and flying drones, includes dry-land amphibious vehicles and vein harvesters, aligns spawn points to each model's wheel or track gauge (including single-stream motorcycles) with cornering roost slip, tints by surface material, and shades hover cushions, water wakes, rotor wash, dropship blasts, and dust trails across dusk, night, and local lamp pools. Dense vehicle and hovercraft formations throttle overlapping interior puffs and lay a shared ground-level dust veil beneath the column so trailing vehicle hulls remain readable.
