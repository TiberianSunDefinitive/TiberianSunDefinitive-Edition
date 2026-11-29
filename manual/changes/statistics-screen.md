---
title: Keep a service record per profile and show it on a v2 statistics screen
category: feature
release: 0.2.0
targets:
- type: system
  id: player-statistics
  effect: added
---

The main menu has a new STATISTICS entry (05, hotkey T). Its preview shows the active profile's win rate as a ring, each kind of play as a results bar, and the last twenty results. Opening it shows the v2 statistics screen. Tabs split the record into All, Campaign, Skirmish, LAN and Online; Left and Right, Tab or 1 to 5 change category. The screen shows games played, win rate, wins and losses, time played, the longest game and streaks. Below those are a results breakdown with the GDI and Nod split, a combat ledger of units and structures built, destroyed and lost and credits harvested and spent, and a chart of recent games with the running win rate. A per-map table marks the most played map as the favourite. On the Campaign tab, a table of the four campaigns shows missions won and lost, time, the quickest mission and wins by difficulty. A list of recent games gives the date, the kind of game, the side, the result, the length, the number of opponents and the difficulty. Esc, Backspace or BACK return to the menu. Every panel shows a short message when nothing is recorded yet.

Each game is recorded once, when its outcome is decided: a win, a loss, leaving the game, or a lost connection. The record is written to RECORD.INI in the profile's folder with the engine's INI class. It replaces the file atomically and keeps the previous copy as RECORD.INI.bak, which is read if the main file is damaged. The record is never written during play and nothing in the simulation reads it, so it has no effect on network sync. Recorded playbacks, observers and benchmark runs are not recorded. A CnCNet match played through a relay counts as Online; one whose machines connect directly, as in the client's LAN mode or the in-game LAN lobby, counts as LAN. Units and structures built come from the score screen's match watcher, so a game loaded from a save only counts what was built after it was loaded.
