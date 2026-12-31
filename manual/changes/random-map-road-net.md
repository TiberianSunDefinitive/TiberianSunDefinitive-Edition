---
title: Join the roads of random maps into one network
category: fix
release: 26.12.21
targets:
- type: system
  id: map-generation
  effect: changed
---

Roads on a random map now lead into each other. The second road to a lone house or to the edge of the map joins the first one instead of beginning again a few cells away, and a new road may end at any road that already leads to its goal instead of running beside it. Where a planned road finds no way, its places try the nearest places and roads of the network.
