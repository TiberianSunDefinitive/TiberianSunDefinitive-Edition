---
title: Default guard stance engages enemy structures and lights its button
category: fix
release: 26.12.4
targets:
- type: command
  id: GuardObject
  effect: changed
- type: system
  id: target-selection
  effect: changed
- type: system
  id: v2-hud
  effect: changed
---

Under Definitive rules, ground units in the default Guard stance now engage any enemy within weapon range, unarmed structures included, while still leaving mission objectives to direct orders and keeping fixed-gun vehicles scanning ahead while on the move. Classic and CnCNet rules keep original Guard targeting unchanged. When stance controls are available, the Guard button on the command bar lights while every eligible selected unit is on Guard and shows a partial indicator for mixed selections.
