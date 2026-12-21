---
title: Add [Pips] offset keys to UI.INI
category: feature
release: 26.12.18
targets:
- type: format
  id: ui-ini
  effect: changed
- type: key
  id: UnitGroupNumberOffset
  effect: added
- type: key
  id: UnitWithPipGroupNumberOffset
  effect: added
- type: key
  id: UnitSpecialPipOffset
  effect: added
- type: key
  id: UnitVeterancyPipOffset
  effect: added
- type: key
  id: InfantryGroupNumberOffset
  effect: added
- type: key
  id: InfantryWithPipGroupNumberOffset
  effect: added
- type: key
  id: InfantrySpecialPipOffset
  effect: added
- type: key
  id: InfantryVeterancyPipOffset
  effect: added
- type: key
  id: BuildingGroupNumberOffset
  effect: added
- type: key
  id: BuildingWithPipGroupNumberOffset
  effect: added
- type: key
  id: BuildingSpecialPipOffset
  effect: added
- type: key
  id: BuildingVeterancyPipOffset
  effect: added
- type: key
  id: AircraftGroupNumberOffset
  effect: added
- type: key
  id: AircraftWithPipGroupNumberOffset
  effect: added
- type: key
  id: AircraftSpecialPipOffset
  effect: added
- type: key
  id: AircraftVeterancyPipOffset
  effect: added
---

`UI.INI` `[Pips]` accepts optional `x,y` pixel offsets for control-group numbers, special pips and veterancy insignia across `Unit`, `Infantry`, `Building` and `Aircraft`. Defaults preserve the existing sprite and HD unit-indicator positions.
