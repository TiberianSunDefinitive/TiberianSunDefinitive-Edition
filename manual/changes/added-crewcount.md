---
title: Per-type CrewCount survivor option
category: feature
release: 26.12.18
targets:
  - type: key
    id: CrewCount
    effect: added
---

Adds `CrewCount` (default `1`, clamped to `[0, 32]`) to techno types, controlling how many crew survivors `TechnoClass::How_Many_Survivors` and `UnitClass::Take_Damage` produce.
