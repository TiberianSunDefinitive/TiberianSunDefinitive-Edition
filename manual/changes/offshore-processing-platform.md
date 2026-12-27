---
title: Support coastal water tech structures in random map generation
category: feature
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
---

Capturable tech structures with `WaterBound=yes` (such as the Definitive ruleset's Offshore Processing Platform) now share a dedicated `Water` tech-structure role in random map generation. The generator places them on clear `LAND_WATER` footprints adjacent to coastal shorelines reachable from every start, balanced by land path distance across starts and skipped on maps without suitable water so offshore rigs never fall back to dry land.
