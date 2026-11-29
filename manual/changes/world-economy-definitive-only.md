---
title: Keep the added world and economy rules out of the Classic and CnCNet rules
category: fix
release: 0.2.2
targets:
- type: system
  id: production
  effect: changed
- type: system
  id: tiberium
  effect: changed
- type: system
  id: starting-forces
  effect: changed
- type: system
  id: capture
  effect: changed
- type: system
  id: cloaking
  effect: changed
---

World and economy changes made for the Definitive rules ran under every ruleset. They now
follow the active ruleset, and under the Classic and CnCNet rules the original game runs:
harvesters use the original Tiberium search (computer harvesters the weighted pick), Tiberium
grows and spreads in the original stepped passes, a structure factory takes one structure at
a time and builds defences with everything else, owned hospitals do not heal map-wide,
hospitals and armories are capturable only with `Capturable=yes`, the day-night cycle and
storm sight loss are off, each player draws their own starting army, Change House hands over
only tagged objects, light towers sweep, the random map generator produces the original map
for a seed, and the computer sees every object and does not demolish cliffs, capture tech or
site defences on wall nodes. Field and aircraft stealth handling and merged visceroids also
behave as in the original game. Nothing changed under the Definitive rules.
