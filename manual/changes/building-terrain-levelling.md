---
title: Level sloped terrain when placing buildings for a cost surcharge
category: feature
release: 26.12.20
targets:
- type: key
  id: BuildingLevels
  effect: added
- type: key
  id: BuildingLevelCostPercent
  effect: added
- type: key
  id: BuildingLevelReach
  effect: added
- type: key
  id: BuildingLevelSlopeSpan
  effect: added
- type: system
  id: production
  effect: changed
- type: format
  id: save-games
  effect: changed
---

Under the Definitive ruleset, ordinary land structures placed by a human player can level sloped ground beneath their foundation at placement using the same corner-height levelling rules as pavement. The ground flattens to clear terrain without laying pavement.

Levelling one or more foundation cells charges a non-refundable percentage surcharge on the building's cost (`BuildingLevelCostPercent`, default `25`), paid from available credits when placed. If credits are short, placement is refused and the structure stays ready to place. Levelled footprints also work with deferred placement over friendly or allied mobile units.

`[General]` adds `BuildingLevels` (default `yes`), `BuildingLevelCostPercent` (default `25`), `BuildingLevelReach` (default `2`) and `BuildingLevelSlopeSpan` (default `4`). Saves record the four keys (`0x000278`); older saves load their defaults. Classic and CnCNet rulesets are unchanged.
