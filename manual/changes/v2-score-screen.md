---
title: Show the v2 score screen after a skirmish or network match, and quit straight out
category: feature
release: 0.2.0
targets:
- type: system
  id: multiplayer-score-screen
  effect: changed
---

A finished skirmish, LAN or online match now ends on the v2 score screen at the play resolution. It shows the outcome in the local player's faction colour, the map, the match length and the rules, then every side's score, units built, killed and lost, structures built, destroyed and lost, and credits harvested and spent. Two sides are drawn facing each other; three or more get a column each in house colour. Beside them, a graph shows each side's army value over the match, and a log lists the key moments: first contact, changes of lead in army value, each side's first lost structure and each defeat. The old 640 by 400 screen is still used when the v2 screens cannot draw.

The graph and the log come from a watcher that only reads the game once a frame, so it has no effect on the simulation or on network sync. A match loaded from a save only has a record from the point it was loaded. Credits harvested are now counted as each harvester unloads; before, the figure was never filled in.

Quitting a match from the abort menu no longer waits for "battle control terminated" to finish. The line starts in the player's own side's voice and plays on while the game returns to the main menu.
