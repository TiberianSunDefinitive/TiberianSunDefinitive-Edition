---
title: Show the Horde Defence tech range on the lobby tech level rows
category: fix
release: 26.12.0
targets: []
---

In Horde Defence the tech level row of the skirmish setup and of the LAN and CnCNet rooms shows the level the players start at and the
level the slider sets, for example "3 TO 10". Players start at the mode's `TechStart=` level and
climb one level every `TechEvery=` levels cleared, up to the slider's level; a slider value at or
below the start level shows one number and is the level for the whole match. The rules did not
change.
