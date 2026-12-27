---
title: Players of a random map are checked to have built the same ground
category: fix
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
---

Before the first frame of a network match the players now also compare the
ground each of them built for a random map: tiles, heights, overlays, trees,
buildings and start points. When the ground differs, the match is refused with
the message that the other players have a different version of the game,
instead of going out of sync later. Both machines write the value to their debug log. Saved games and maps
that are read from a file are checked as before.
