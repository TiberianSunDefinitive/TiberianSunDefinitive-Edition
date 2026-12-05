---
title: One aircraft per helipad
category: balance
release: 26.12.1
targets:
- type: system
  id: production
  effect: changed
- type: system
  id: aircraft-operations
  effect: changed
- type: system
  id: v2-hud
  effect: changed
---

A house now owns at most as many aircraft that dock at a helipad (Orca Fighter, Orca Bomber, Harpy, Banshee) as it has helipads, counting those built, in production and queued. There is no free extra slot. When every pad is taken the aircraft cards show `NO PAD` and their tooltip says why; a further order is refused. Losing or selling a helipad destroys no aircraft: queued orders that no longer have a pad are dropped (they were not paid for), and new ones wait until the count fits again. An aircraft that finds no free pad still lands on the ground. Aircraft that do not dock at helipads, such as the Carryall, are not counted. Computer houses in skirmish and network games follow the same rule; in the campaign it binds the player only, and aircraft a mission hands out count toward the player's pads.
