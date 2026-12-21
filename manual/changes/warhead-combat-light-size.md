---
title: Add warhead CombatLightSize flash scale option
category: feature
release: 26.12.18
targets:
- type: key
  id: CombatLightSize
  effect: added
---

Warhead sections in `RULES.INI` accept optional `CombatLightSize=` (default `0`). Positive values clamp to `[0, 1]` and scale the flash size from `0` to `63` without the legacy minimum of `21`; zero or non-finite values keep the damage-based `[21, 63]` calculation.
