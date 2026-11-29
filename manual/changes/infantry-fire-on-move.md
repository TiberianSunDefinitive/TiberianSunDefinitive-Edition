---
title: Let a player's infantry fire on the move
category: feature
release: 0.2.14
targets:
- type: system
  id: target-selection
  effect: changed
- type: format
  id: save-games
  effect: changed
---

With `InfantryFireOnMove=yes` (`[General]`; code default no; the Definitive rules set yes), a
player's armed soldier on a move order that finds an enemy in weapon range stops at its next step,
fires one shot with its normal firing frames and walks on to its destination. After a shot it walks
two seconds before it stops again. Engineers, spies, medics, jumpjet infantry and soldiers held
prone are left out. Saves keep a stopped soldier's destination.
