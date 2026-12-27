---
title: Support Blue Tiberium pre-stock for OLL storage silos
category: feature
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
---

Tech silos can now set `InitialTiberium=` (such as `Vinifera` on the Definitive ruleset's OLL Tiberium Silo) to pre-stock that Tiberium variety when placed neutral or civilian. In random map generation, Blue Tiberium silos share their own Tiberium role, prefer sites beside Blue Tiberium fields when present, and fall back cleanly to any Tiberium field before standalone placement.
