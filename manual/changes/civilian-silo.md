---
title: Group tech silos beside Tiberium fields and pre-stock neutral tech silos
category: feature
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
---

Capturable tech structures with `Storage=` above 0 (such as the Definitive ruleset's Civilian Silo) now share a dedicated `Silo` tech-structure role in random map generation. Like income tech structures, the generator places them beside a Tiberium field clear of civilian buildings, falling back to a standalone site when the map has no Tiberium or no fair fieldside site passes.

When placed for a neutral or civilian house by random map generation or a scenario's `[Structures]` section, a `TechBuilding=yes` structure with `Storage=` above 0 starts half full of Riparius Tiberium (`Storage / 2` bails). Capturing the structure transfers those stored bails and its storage capacity to the capturing house, while destroying it scatters the remaining bails onto nearby cells.
