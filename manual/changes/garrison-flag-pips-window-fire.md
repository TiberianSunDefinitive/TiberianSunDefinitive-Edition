---
title: Restore the garrison flag and add occupant pips and window fire
category: feature
release: 0.2.15
targets:
- type: system
  id: capture
  effect: changed
---

A garrisoned civilian structure flies the holder's flag again instead of the roof lamp of 0.2.12, and shows a row of passenger-style pips over it, one per place, filled for each soldier inside. In the GPU world view each shot flashes a manned window on the wall facing the target, rifles and machine guns draw a tracer to it, and dust rises at the door when soldiers enter or leave. `GarrisonEffects` in the `[Developer]` section of `SUN.INI` scales the flashes, tracers and dust; without the key they are at full strength.
