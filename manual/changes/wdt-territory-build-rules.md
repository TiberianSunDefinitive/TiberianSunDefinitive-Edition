---
title: Apply tour territories' MCV, superweapon and player-count rules
category: fix
release: 0.2.0
targets:
- type: system
  id: world-domination
  effect: changed
---

`AllowMCV=no` and `Superweapons=no` in `WDTRULES.INI` now apply: no house
can build an MCV or gain a superweapon power, and structures or upgrades
whose only role is a superweapon are not offered. A
territory with `Bases=no` is no longer a short game, so the Strike Force
profile is not lost on the first frame. One-on-one territories generate
two-player maps instead of four, and a locked territory's ion storm box
cannot be changed in the map preview. A territory also resets shroud,
weather, multi-engineer and game mode instead of keeping the last
skirmish's settings.
