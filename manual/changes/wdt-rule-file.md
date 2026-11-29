---
title: Give tour territories set rules, set maps and a front that follows the map
category: feature
release: 0.2.0
targets:
- type: system
  id: world-domination
  effect: changed
---

The tour reads `WDTRULES.INI` from beside the game. Each territory names
a rule profile and may override any of its keys. The file sets the tech
level, credits, starting units, bases, crates, short game, fog, ion
storms, player count, and the generator settings and seed, so a territory
is always fought on the same battlefield under the same rules. With
`LockMap=yes` none of it can be changed in the map preview.

The file also lists each territory's neighbours and start side. A win or
loss now opens the loser's ground next to the fought territory, up to
`FrontSize` contested territories at once, instead of the next entry in
the territory list. Without the file the compiled rules and the list
order are used as before.

The World Domination Tour is a main menu entry of its own, below
Campaign. It is no longer a footer link.
