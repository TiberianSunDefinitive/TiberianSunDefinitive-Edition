---
title: Choose ion storms in the lobby; the weather cycle brings regular storms
category: feature
release: 0.2.30
targets:
- type: system
  id: ion-storms
  effect: changed
- type: format
  id: spawn-ini
  effect: changed
---

On the Definitive rules a skirmish or network match has an **Ion storms** rule beside **Active weather**, On or Off. It starts as the map's own `[SpecialFlags] IonStorms`, and the host can switch storms off on a storm map or on for any map; guests see the host's choice. On, every ion system of the weather cycle is a gameplay ion storm, snow maps included: the warning, then aircraft grounded and radar down. Off, the cycle brings a regular storm in its place: heavy rain in the violet storm look, with lightning bolts that strike the ground in view but do no damage and do not touch play. With Active weather off there is no weather, as before.

`IonStorms=Yes` or `No` under `[Settings]` in `SPAWN.INI` sets the rule for a launched match; without the key the map decides. The choice is stored in the match's special flags, so a saved game keeps it. The Classic and CnCNet rules, the campaigns and the World Domination Tour are unchanged.
