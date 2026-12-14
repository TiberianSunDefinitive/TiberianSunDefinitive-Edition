---
title: Shroud soft edge widths past 1.2 cells draw a wider fade
category: feature
release: 26.12.13
targets:
- type: key
  id: ShroudFeatherWidth
  effect: changed
---

In 26.12.12 every **Soft edge width** past 1.2 cells in **Options → Video → Shroud** drew the same edge as 1.2. Now each step past 1.2, up to the slider's top of 4.0, widens the fade over explored ground, to about two and a half cells at 4.0. The wider fade is never darker than the 1.2 edge is where explored ground meets the shroud. Up to 1.2 the edge is drawn as before. A lone unexplored cell and thin unexplored strips stay fully black, and hidden ground is no lighter than at 1.2. Fog of war widens the same way. The radar and the interface do not change. The default stays 0.5.

Two limits. At the wide settings, explored ground narrower than the fade, such as a single explored cell or a corridor one cell wide, darkens toward the shroud, and a thin darker rim follows the outline of the explored area. Past about 1.8 a 0.1 step is hardly visible on temperate ground.
