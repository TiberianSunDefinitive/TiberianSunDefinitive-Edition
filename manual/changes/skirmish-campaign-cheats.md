---
title: Add cheats for skirmish and the campaign
category: feature
release: 0.2.0
targets:
- type: system
  id: v2-shell
  effect: changed
- type: format
  id: save-games
  effect: changed
---

The Game page of the options screen has a Cheats group with five rows, all off
by default and kept in `SUN.INI` under `[Cheats]`: God mode (`GodMode=`, your
units and buildings take no damage), Moneybags (`Moneybags=`, spending never
lowers your balance and at least 1,000,000 credits are available), Social
Engineering (`SocialEngineering=`, both sides' structures from any construction
yard, tech level 10 and no prerequisites), Manifest Destiny (`ManifestDestiny=`,
super weapons recharge at once and a running Firestorm wall does not drain) and
I can see everything (`ICanSeeEverything=`, no shroud). They work in skirmish
and the campaign only; in network, launched and observed games the rows are
disabled and the cheats are off. A match in which any cheat was on is unrated:
it leaves no statistics, medal, Hall of Fame entry or World Domination Tour
result, the score screen says so, and its saves are marked "CHEATS · UNRATED"
in the save lists. A campaign mission won with cheats is still marked
completed, so the campaign advances and the mission can be replayed, but it has
no rank, medal, time or achievement credit and never replaces a rated record.
