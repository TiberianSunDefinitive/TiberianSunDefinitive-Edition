---
title: Add the Abandoned War Factory tech structure and loose cameo files
category: feature
release: 0.2.7
targets:
- type: system
  id: capture
  effect: changed
- type: system
  id: production
  effect: changed
- type: system
  id: map-generation
  effect: changed
- type: system
  id: sidebar
  effect: changed
---

The Definitive rules add `CAOLDWF`, the Abandoned War Factory: a ruined Tiberian Dawn weapons factory drawn with the `GAOLDCC3` art. It stands neutral, an engineer captures it, and it cannot be built or sold. Its holder builds eight Tiberian Dawn vehicles there and at no other factory: `TD1TNK`, `TD2TNK`, `TD4TNK`, `TDJEEP`, `TDM113`, `TDMLRS`, `TDARTY` and `TDFTNK`. The factory and the vehicles are `Owner=Neutral`, and a factory builds only vehicles whose owners overlap its own. The vehicles leave the sidebar when the last Abandoned War Factory is lost. The random map generator places it beside a road like a mech bay; a map places it by type name. It is not capturable in Orbital Drop or Disc Arena, and Horde Defence bars its vehicles with every other vehicle. The Classic and CnCNet rules do not have it.

Under every ruleset, a `Cameo=` file that no archive holds is now read from the game folder, so a loose cameo shows in place of the blank one.
