---
title: Warhead CellAnim list for explosion cell animations
category: feature
release: 26.12.18
targets:
  - type: key
    id: CellAnim
    scope: warheadtype
    effect: added
---

Warhead sections accept `CellAnim` to list animations picked at random when `CellAnimChance` succeeds on an affected cell. Omitted or empty lists fall back to `[AudioVisual] OnFire`.
