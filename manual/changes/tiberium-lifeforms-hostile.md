---
title: Player units fight hostile Tiberium lifeforms
category: fix
release: 26.12.13
targets:
- type: system
  id: target-selection
  effect: changed
---

A human player's units now treat an armed Tiberium lifeform (Adult Visceroid, Tiberium Floater, Tiberian Fiend) as an enemy when the lifeform's own house does not count the player as an ally. Campaign maps list Neutral among the player's allies while Neutral does not list the player, so Neutral's lifeforms attacked the player's units and those units neither fired on their own nor returned fire; in skirmish, Neutral's lifeforms were skipped as a passive house's units. Guard scans, return fire, independent tertiary weapons and the attack cursor now pick these lifeforms up. Baby Visceroids, which carry no weapon, are still left alone, and computer houses are unchanged.
