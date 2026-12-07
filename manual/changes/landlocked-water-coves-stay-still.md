---
title: Landlocked coves stay still instead of taking river currents
category: fix
release: 26.12.4
targets:
- type: system
  id: ion-storms
  effect: changed
---

In the GPU world view, narrow landlocked coves, dead-end inlets, and enclosed river-like channels with no waterfall source and no opening onto the map edge stay still instead of taking a directional current. Channels driven by a waterfall lip or foot, or running out to the edge of the map, continue to flow as before. It changes only what is drawn.
