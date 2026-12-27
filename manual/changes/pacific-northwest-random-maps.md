---
title: Add the Pacific Northwest environment to random maps
category: feature
release: 26.12.20
targets:
- type: key
  id: Biome
  effect: changed
- type: key
  id: DryShoreSet
  effect: added
- type: key
  id: DryRiverSet
  effect: added
- type: key
  id: SwampPatchSet
  effect: added
- type: key
  id: BeachPieceSet
  effect: added
- type: key
  id: MountainSet
  effect: added
- type: key
  id: RequiredForRMG
  effect: changed
- type: key
  id: RegionSize
  effect: changed
- type: key
  id: Vegetation
  effect: changed
- type: key
  id: Enabled
  scope: tiberium-flora
  effect: changed
- type: format
  id: theater-control
  effect: changed
- type: system
  id: map-generation
  effect: changed
---

The random map page offers Pacific Northwest as an environment, `Biome=5` in a map seed file. Such a map has much forest, green ground, lakes, rivers with more waterfalls, more cliffs, villages in place of towns, gravel bars by the rivers and, with the Firestorm addon, a few patches of crystal ground. Wet maps may lie by the open sea, the shores are sand, stony or rocky beaches with driftwood and boulders, one river in three is a dry bed that units can cross, and swamp pools lie in the low woods. Mountain ranges stand along the edges of the map and between start points, some with a foot in the sea, a waterfall or crystals, and ferns, fungi, rushes, kelp and shrubs grow in the woods and along the water. Lamps, poles, rails, signs, wrecks and camps stand beside the roads, and a belt of sick and crystallized trees surrounds every tiberium field from the start. Growing tiberium changes more trees during play, and none of them turns into a blossom tree. The environment is offered only where the theater's files are installed. The tile sets the five new roles name keep their artwork on a generated map without a `RequiredForRMG` line.

A World Domination Tour territory can use it with `Biome=PacificNW` in `WDTRULES.INI`; none does yet. The other environments generate the same maps as before, apart from those with a narrow elevated bridge.
