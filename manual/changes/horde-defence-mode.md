---
title: Add the Horde Defence game mode
category: feature
release: 0.2.4
targets:
- type: system
  id: starting-forces
  effect: changed
- type: format
  id: save-games
  effect: changed
---

Horde Defence is a skirmish and network mode for one to four players, computers included, all on one team whatever the lobby's teams say. A fifth seat is refused in the skirmish setup, the LAN room and the CnCNet room. Every player starts with a base unit. After a 120-second build-up, levels of infantry from a house nobody plays, named Horde, walk in from stretches of the map edge on each player's side, marked by an arrow, a radar ping and an EVA warning 15 seconds ahead, in groups of 6 to 12 that march on the nearest structure and then hunt. Fresh soldiers take no damage for six seconds or until four cells inside the map, nothing can be built within eight cells of a spawn stretch, at most 120 to 240 horde soldiers are alive at once by player count, and soldiers stopped by walls attack the wall towards the nearest Construction Yard. A level's size grows with the level, the number of players (a computer ally counts as 0.6) and the lobby's computer difficulty (Easy, Normal, Hard), and its mix of infantry types changes about every 17 levels. On Normal, from level 29 some soldiers are veterans, from level 62 some are elites, and from level 92 all are elites. A rest of 30 seconds follows the death of a level's last soldier. Clearing level 100 wins; when no player holds a Construction Yard or the base unit for one, the match is lost. The mode has no time limit. The tracker at the top of the battlefield shows the level, the enemies left and the time to the next level. The Horde house is left out of the score screen, the in-game score card and match records.

The mode is `[HordeDefence]` in `MODES.INI` (`Horde=yes`); its values are in `[HordeDefence]` and `[HordeBands]` of `HORDE.INI` beside the game. In the LAN room every mode's `MaxPlayers=` is now enforced, as the skirmish setup and the CnCNet room already did. Saves carry the mode's state; saves made before it load without it.
