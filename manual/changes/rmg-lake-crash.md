---
title: The random map generator no longer crashes while seeding a lake on symmetric maps
category: fix
release: 26.12.17
targets:
- type: system
  id: map-generation
  effect: changed
---

Generating a map with Rotate 180 or Four-way symmetry and water could end the game with an access violation in `Seed_Lake` once the rivers had used most of the water budget. The lake spread wrote more cells than its scratch array held and overwrote the queue that orders the spread. Lake and frozen-lake spreads now size the array for every cell they can queue, and the region, water-region, start-area and Tiberium spreads stop queueing when their arrays are full. Seeds and settings that built a map before build the same map.
