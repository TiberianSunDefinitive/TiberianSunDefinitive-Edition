---
title: Warhead CellSpread blast radius
category: feature
release: 26.12.18
targets:
  - type: key
    id: CellSpread
    effect: added
---

Warhead sections accept `CellSpread` (default `-1`). Non-negative values replace legacy `Spread` falloff and the 3x3 cell sweep with a circular radius in cells, nearest-occupied-cell building distance, and linear `PercentAtMax` falloff.
