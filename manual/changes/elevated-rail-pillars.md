---
title: Standalone elevated rail support pillars
category: feature
release: 26.12.20
targets:
- type: key
  id: RailPillar
  effect: added
- type: system
  id: movement-and-terrain
  effect: changed
---

Terrain types now accept `RailPillar=yes` (default `no`) for standalone elevated-rail support pillars that can be placed on land, slopes, roads, water, and beneath elevated rail decks while sorting behind overhead decks and trains.
