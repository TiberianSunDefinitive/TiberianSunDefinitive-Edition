---
title: Play skirmish computer seats at the difficulty they show
category: fix
release: 0.2.0
targets:
- type: system
  id: v2-shell
  effect: changed
- type: system
  id: player-statistics
  effect: changed
---

A skirmish computer seat set to Easy AI played the strongest computer, and one
set to Hard AI ("Brutal Enemy") played the weakest. The skirmish setup screen
and the older skirmish dialog handed the seat's level to the game unconverted,
while the game reads a low number as a strong computer. Both now convert it, so
an Easy seat plays the weakest rules table (`[Difficult]`) and a Hard seat the
strongest (`[Easy]`), in every ruleset. Medium seats are unchanged. The LAN
lobby, the CnCNet room, client launch files and the World Domination Tour
already converted their setting and play as before.

A remembered seat keeps the level it shows: a seat saved as Easy stays Easy and
now plays easy.

A match against computers is recorded in the profile at the level of the
hardest computer opponent actually played, not at the first seat's setting.
Earlier skirmish records kept the setting, so a record marked Easy from before
this change was played against the strongest computer.

The debug log names each computer house at match start with its level, its
handicap and the rules table it received.
