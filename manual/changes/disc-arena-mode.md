---
title: Add the Disc Arena game mode
category: feature
release: 0.2.3
targets:
- type: system
  id: starting-forces
  effect: changed
- type: format
  id: save-games
  effect: changed
---

Disc Arena is a skirmish and network mode in which every player and computer plays GDI with no base, no starting army and nothing to build. Each player's only units are Disc Throwers (`E2`), brought by dropship to the player's start position: 8 at the start, then 4 every 45 game seconds, never past 12 living Disc Throwers per player. Each enemy Disc Thrower killed scores one point for the house that owned the killer; allies' and a player's own soldiers score nothing. After 10 game minutes the team with the most points wins; a shared top score goes to sudden death, won by the first point that puts one team ahead. Teams are set in the lobby and alliances cannot change during the match. A player with no soldiers left waits for the next drop and is not defeated. The tracker at the top of the battlefield shows the time left, the local player's next drop and every team's score.

The mode is `[DiscArena]` in `MODES.INI` (`DiscArena=yes`); its values are in `[DiscArena]` of `DISCARENA.INI` beside the game (`Unit=`, `MatchMinutes=`, `WaveSeconds=`, `FirstDrop=`, `WaveDrop=`, `Cap=`, `Points=`). Saves carry the mode's state; saves made before it load with the mode cleared.
