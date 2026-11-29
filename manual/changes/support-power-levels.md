---
title: Give support powers levels earned by match score
category: feature
release: 0.2.14
targets:
- type: key
  id: UpgradeScore
  effect: added
- type: key
  id: UpgradeStrength
  effect: added
- type: key
  id: UpgradeArea
  effect: added
- type: format
  id: save-games
  effect: changed
---

A support power section takes three level keys. `UpgradeScore=` lists the match score at which each level above
the first is reached, up to four. `UpgradeStrength=` and `UpgradeArea=` list each of those levels' multipliers;
a missing entry is 1. Without `UpgradeScore=` a power has one level. The levels apply under the Definitive rules
only.

Strength scales an air raid's aircraft firepower and the firepower and armour of a drop's units. Area scales an
air raid's area, a radar scan's reveal radius (at most 10 cells) and the seeding bomb's radius (at most 5). The
level is the owner's when the power fires. The power's button shows the levels as pips, and the player gets a
message when a level is reached. Saves carry the keys.
