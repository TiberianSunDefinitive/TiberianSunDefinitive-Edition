---
title: Give the quays of random maps a road
category: fix
release: 26.12.21
targets:
- type: system
  id: map-generation
  effect: changed
---

Small harbors on random maps are built where a road is near, and the road to a quay may be up to fourteen cells long instead of eight. A place whose quay no road can reach is given up as long as there is a better one.
