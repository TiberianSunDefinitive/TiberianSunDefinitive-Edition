---
title: Hold zone and subzone ids as 32-bit values
category: fix
release: 26.11.0
targets:
- type: system
  id: route-search
  effect: changed
credit: [ZivDero]
---

Terrain zone and subzone ids are now 32-bit values throughout the zone tables and the route search, so a large map with more than 32767 subzones no longer indexes them with a negative number. A terrain change at the bottom or right edge of the playfield also stays inside the zone tables. Routes on maps that already fit in 16-bit ids are unchanged.

Saved games carry the wide ids from save format 0x000236. A save written by an earlier build still loads: its 16-bit ids are widened as the map is read.
