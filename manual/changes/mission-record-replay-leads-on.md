---
title: A mission replayed from the campaign page leads on to the next mission again
category: fix
release: 26.12.15
targets:
- type: system
  id: campaign-progression
  effect: changed
---

A mission played again from the campaign page's mission record, whether it was won before or passed by on another branch, is now the campaign picked up at that mission. Won, it goes on to the debrief, the map selection and the next mission's briefing as it does the first time, in both Tiberian Sun campaigns and in Firestorm, instead of ending back on the mission record. Lost, it offers Retry as before. It is still played on the difficulty picked on the record, and the player's own difficulty setting is not changed. Winning a campaign's last mission again plays the campaign's ending. Only a mission the campaign map has no place for is still played as a one-off that ends back on the record. A game saved during a replay in an older build stays a one-off when it is loaded.
