---
title: Landed idle aircraft switch their lights off
category: fix
release: 26.12.13
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

At night an aircraft that has landed away from a pad and has nothing to do now turns off its navigation lights and the light it throws on the ground, after the same short wait and fade as a parked vehicle's headlights. Its lights stay on while it flies, takes off, is about to move, or unloads, and come back as soon as it gets an order.
