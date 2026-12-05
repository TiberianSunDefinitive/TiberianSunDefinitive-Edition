---
title: Aggressive units leave mission objectives alone and show no letter
category: fix
release: 26.12.1
targets:
- type: command
  id: AggressiveStance
  effect: changed
---

A unit on the aggressive stance no longer picks the map's objectives by itself: an object a trigger on its own tag watches for being destroyed, attacked, damaged, spied, stolen or (a structure) entered, and every object of a house whose losses a trigger turns into a lost mission, such as the civilians of a town to protect. A direct attack order on one still works. The objectives come from the map's triggers and tags, so no list per mission is kept. The red `A` under an aggressive unit is gone; hold ground and hold fire keep their letters.
