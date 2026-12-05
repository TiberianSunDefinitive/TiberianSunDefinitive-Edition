---
title: Player crushers run over enemy infantry when attacking
category: feature
release: 26.12.1
targets:
- type: key
  id: PlayerAutoCrush
  effect: changed
---

A player's vehicle that can crush infantry now drives over an enemy soldier it is attacking or attack-moving against once the soldier is within `Crush=` cells, instead of stopping to shoot. It never does so to its own, allied, neutral or civilian infantry, and never on hold ground or hold fire. Enemy infantry standing in its path is run over as before. `[CombatDamage] PlayerAutoCrush=yes` in the game's rules turns it on; `no` keeps the old behaviour.
