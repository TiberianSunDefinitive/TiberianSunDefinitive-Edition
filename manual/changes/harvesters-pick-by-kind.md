---
title: Harvesters pick a field by its Tiberium kind, then by driving distance
category: fix
release: 26.12.1
targets:
- type: system
  id: tiberium
  effect: changed
---

When a harvester chooses a new field, the most valuable kind of Tiberium within reach now wins, and among fields of that kind the one with the shortest drive (there and back to the refinery, measured along the real path round cliffs and water) wins. How dense a field is no longer counts, so a harvester no longer passes a near green field for a thicker green one further away.
