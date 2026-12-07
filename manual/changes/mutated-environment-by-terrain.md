---
title: Give maps with mutated ground the Mutated environment
category: feature
release: 26.12.2
targets:
- type: system
  id: ion-storms
  effect: changed
---

A map that names no environment of its own now gets the Mutated environment (green haze, Tiberium spores and gas, and the Mutated cloud and light-shaft look) when its terrain derives from Firestorm's Mutated map terrain (`BIOME_MUTATED`): `[RandomMap] Biome=4` or at least `5` cells in `1,000` (`5` per-mille) belonging to Firestorm's four Mutated terrain sets — crystal ground/blends and crystal cliffs, swamp and swamp/water blends, blue mold and mold/clear blends, or `FONA*` alien pod flora — with at least one mutated Firestorm ground cell (`Crystal`, `Swamp`, or `Blue Mold`) so clear maps carrying `FONA*` flora alone stay Temperate. Vanilla Tiberian Sun veins, veinholes, and generic Tiberium flora never trigger the Mutated environment. Snow maps keep the Tundra environment whatever they hold.

The count is taken once from the map as it is read, or as it was saved when a game is loaded. A map's own `[Weather] Environment=` and a generated map's `[RandomMap] Biome=` still decide first. It changes only what is drawn: nothing here touches the game, saves or the network.
