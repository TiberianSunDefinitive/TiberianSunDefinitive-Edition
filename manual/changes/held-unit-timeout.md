---
title: A held finished unit is refunded after a timeout
category: balance
release: 26.11.2
targets: []
---

A finished vehicle, infantry unit or aircraft of a human player that finds no free exit now waits 60 seconds of game time, then is cancelled and refunded as in the original game. `HeldUnitTimeout=` in `[General]` sets the seconds; 0 waits for ever. A right click on its sidebar icon cancels it at any time. The countdown is not saved and starts again after a load. Computer houses are unchanged. This changes the simulation under the Definitive rules.
