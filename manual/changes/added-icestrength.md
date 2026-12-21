---
title: Configurable IceStrength threshold for ice cracking
category: feature
release: 26.12.18
targets:
  - type: key
    id: IceStrength
    effect: added
---

`[CombatDamage]` accepts `IceStrength` (default `0`). Positive values require `Random_Pick(0, IceStrength) < strength` before an eligible explosion cracks ice; zero or negative values skip the roll.
