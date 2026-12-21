---
title: Optional inclusive explosion edge check
category: feature
release: 26.12.18
targets:
  - type: key
    id: ExplosionEdgeInclusive
    effect: added
---

`[CombatDamage]` accepts `ExplosionEdgeInclusive` (default `no`). Setting it to `yes` switches legacy `Spread` explosion checks from `distance < range` to `distance <= range`.
