---
title: Let the host's list decide who sits in a classic network game
category: fix
release: 26.12.20
targets:
- type: system
  id: cncnet-lobby
  effect: changed
- type: key
  id: Official
  scope: multiplayer-maps
  effect: changed
- type: key
  id: GameClosed
  effect: changed
---

In the classic network lobby the host's list decides who has a seat: a kicked player loses it at once, and a player who comes back gets a new one. A request to join ends after 10 seconds without an answer, and a player waiting to enter a room reads "Game was cancelled." when its host leaves. A match that is already running is no longer listed, and its game leaves the list without the `GameClosed` sound.

A guest can accept only when their machine knows every player, and reads then, not after the start, that one of the game's own maps is missing or that a different map of theirs has the file name of the host's. The start waits up to 8 seconds until every guest has the last options.

Names are compared without regard to upper and lower case, names and map titles may hold commas and colons, and a third player without a serial number is let in. A map from the host can be 12 MiB at most, is stored only when all of it has arrived, and never replaces one of the guest's own; `LANMAPS.TXT` lists these maps. The picture of a random map reaches every guest. The message that a map is too small for the room gives the right number of players.
