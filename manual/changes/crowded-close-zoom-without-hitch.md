---
title: The first close zoom over a crowded city no longer hitches
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

On a 4K screen the first zoom to 4x over Tokyo held one picture up for about 35 ms, twice as long as the ones around it. The graphics card's largest textures for the models of a crowded view were made in that moment. They are now made before the first picture of a match, like those of the other zoom stops, when the card has the memory to spare. Nothing is drawn differently.
