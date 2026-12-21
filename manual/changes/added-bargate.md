---
title: BarGate drawing option for gates
category: feature
release: 26.12.18
targets:
  - type: key
    id: BarGate
    effect: added
---

When set to `yes`, `BuildingClass::Draw_It` uses `ZGRAD_90DEG` for every gate frame rather than switching to `ZGRAD_GROUND` past half-open. Frame selection and blocking stay unchanged.
