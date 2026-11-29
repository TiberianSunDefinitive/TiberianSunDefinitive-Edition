---
title: Keep a map's crates in every game type
category: feature
release: 26.11.3
breaking: true
migration:
- Remove the crate overlay from a multiplayer map that should not hand one out, or set `MapCratesKept=no` in `[General]`. Under the Definitive rules a crate the map draws is placed in every game type, and switching the match's Crates option off no longer removes it.
targets:
- type: system
  id: crates
  effect: changed
- type: key
  id: Crate
  effect: changed
- type: key
  id: MapCratesKept
  effect: added
credit: [ZivDero, Rampastring]
---

Under the Definitive rules, crates a map places in its overlay layer are kept in skirmish and network games; they used to be removed outside campaigns. The match's Crates option now controls random crates only. `MapCratesKept=no` in `[General]` restores the removal. This changes the simulation under the Definitive rules.
