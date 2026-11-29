---
title: Player statistics
summary: "Keeps a service record for each profile and shows it on the Statistics screen."
category: interface-controls
keys: []
related:
  - type: system
    id: achievements
  - type: system
    id: v2-shell
---

Each game is recorded once, when its outcome is decided: a win, a loss, leaving the game, or a lost connection. The record is written to `RECORD.INI` in the profile's folder. The file is replaced atomically and the previous copy is kept as `RECORD.INI.bak`, which is read if the main file is damaged. The record is never written during play and nothing in the simulation reads it, so it has no effect on network sync. Recorded playbacks, observers and benchmark runs are not recorded. A CnCNet match played through a relay counts as Online; one whose machines connect directly, as in the client's LAN mode or the in-game LAN lobby, counts as LAN. Units and structures built come from the score screen's match watcher, so a game loaded from a save counts only what was built after the load.

The Statistics screen splits the record into All, Campaign, Skirmish, LAN and Online tabs. It shows games played, win rate, wins and losses, time played, the longest game and streaks, a results breakdown, a combat ledger of units and structures built, destroyed and lost and credits harvested and spent, a per-map table and a list of recent games. The Campaign tab adds a table of the four campaigns. A match against computers is recorded at the level of the hardest computer opponent actually played.
