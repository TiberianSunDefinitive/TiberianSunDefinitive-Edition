---
title: Bound route length and zone table writes
category: fix
release: 0.2.41
targets:
- type: system
  id: route-search
  effect: changed
credit: [ZivDero]
---

A route search no longer extends a path past 2000 cells, so the move list and height list it fills cannot overrun. The search tables are cleared when a map is sized, so a first search no longer reads stale cell stamps. A terrain change near the bottom or right edge of the playfield no longer clears subzone identifiers past the end of the zone tables, and the zone tables are released as arrays.
