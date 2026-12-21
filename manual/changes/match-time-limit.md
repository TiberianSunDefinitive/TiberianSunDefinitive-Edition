---
title: Add a match time limit and the Timed Battle mode
category: feature
release: 0.2.4
targets:
- type: system
  id: v2-shell
  effect: changed
- type: system
  id: cncnet-lobby
  effect: changed
- type: format
  id: save-games
  effect: changed
---

The skirmish setup, the local network room and the CnCNet room have a **Time limit** line: Off, 5, 10, 15, 20, 30, 45 or 60 minutes. The host picks it and it reaches the guests with the room's other rules. When time runs out, the team with the highest score wins and every other player loses; a shared top score goes to sudden death, won by the first team to pull ahead. Until then the mode plays as usual. The score is the one the end-of-match screen counts (the value of what a player destroyed and captured, and Tiberium harvested); in Sole Survivor it is kills. While a limit is set, destroying your own or an ally's units scores nothing. A tracker at the top of the battlefield shows the time left and every team's score.

A mode's `TimeLimit=` in `MODES.INI` gives the line's starting value when the mode is picked (0 or absent: Off). Timed Battle has been retired as a separate mode; select a time limit directly on Battle (or any eligible mode). Disc Arena keeps its own clock and ignores the line. The CnCNet room writes `TimeLimit=` to `SPAWN.INI`; a file without it plays the mode's own value. Saves carry the limit; saves made before it load with none.
