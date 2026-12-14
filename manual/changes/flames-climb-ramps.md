---
title: Flame streams climb ramps
category: fix
release: 26.12.13
targets:
- type: system
  id: particle-systems
  effect: changed
---

A flame stream, such as the Devil's Tongue's, now climbs a ramp and burns a target higher up the slope. Before, a flame particle died on any rise of the ground, so the stream stopped at the foot of every slope. It still dies against a cliff face: a rise of a whole height level or more than a ramp could give over one step.
