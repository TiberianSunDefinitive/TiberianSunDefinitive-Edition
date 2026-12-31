---
title: The best efficiency list names the missions
category: feature
release: 26.12.20
targets:
- type: system
  id: campaign-progression
  effect: changed
---

The list on the campaign debriefing is now **Best efficiency** and names the mission of every entry, with the player's name beside it when several players have entries. Each mission stands in it once for each player, with the best rating, and the mission just won is marked. The names are stored in `HALLFAME.DAT` behind the old table, which keeps its form. Entries from before this change carry no mission name; they stay in the file and are not listed.
