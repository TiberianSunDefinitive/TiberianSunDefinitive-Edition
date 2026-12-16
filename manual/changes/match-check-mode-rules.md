---
title: Compare the game mode's rules files at match start
category: fix
release: 26.12.17
targets: []
---

The check at the start of a match now also covers the rules files a game mode adds, such as `HORDE.INI`, and `TSPIKE.INI`, which every Definitive match reads. Players whose copies differ are refused with the message that the other players have a different version of the game, instead of drifting out of sync later.
