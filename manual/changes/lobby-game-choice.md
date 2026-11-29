---
title: Pick Tiberian Sun or Firestorm in the skirmish setup and the lobby rooms, not on the main menu
category: feature
release: 0.2.0
targets:
- type: system
  id: v2-shell
  effect: changed
- type: system
  id: cncnet-lobby
  effect: changed
---

The main menu no longer has a RULES tile or a `G` key to switch between Tiberian Sun and Firestorm. The game a match is played as is now chosen where the match is set up:
- the skirmish setup has a **Game** line above **Ruleset**
- a room on the local network or on CnCNet has a **Game** line with the mode and the ruleset; it takes the place of the Firestorm checkbox

The host of a room picks the game. Guests see it but cannot change it, and it reaches them with the room's other rules, exactly as the Firestorm checkbox did; the match is still started with `Firestorm=` in `SPAWN.INI`. A guest without Firestorm installed is told so and cannot ready up for a Firestorm room.

Changing the game reads the map list again, since Firestorm adds its own maps: on Tiberian Sun alone they are not listed. The map that was picked stays picked when the other game lists it too.

Each place remembers its own last choice:
- skirmish, with the rest of the player's skirmish setup (`Firestorm` under `[Setup]`)
- CnCNet rooms, `RoomFirestorm` under `[CnCNet]` in `SUN.INI`
- local network rooms, `LanRoomFirestorm` under `[CnCNet]` in `SUN.INI`

Leaving a lobby puts back the game that was in force when it was opened. The campaigns are unaffected: each campaign row still plays under its own game.

The rules panel of the skirmish setup was laid out again: the Mode, Game and Ruleset rows, the line describing them, the sliders and the rules now each have their own evenly spaced row, the rules sit in three columns, and the panel is sized to hold all of them, so none are cut off by the player table below.
