---
title: Honour BuildLimit for plug-in upgrades
category: feature
release: 0.2.1
targets:
- type: system
  id: production
  effect: changed
---

`BuildLimit=` on a plug-in upgrade (a structure with `PowersUpBuilding=`) now counts
the copies already plugged into the house's standing hosts, plus copies in production,
queued or awaiting placement. A plug lost with its host stops counting. The Definitive
rules set `BuildLimit=1` on Seeker Control and the Drop Pod Node; their cameo greys
with "Limit". No stock plug sets the key, so the Classic and CnCNet rules are unchanged.
