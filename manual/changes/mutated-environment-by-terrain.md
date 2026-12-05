---
title: Give maps with mutated ground the Mutated environment
category: feature
release: 26.12.2
targets:
- type: system
  id: ion-storms
  effect: changed
---

A map that names no environment of its own now gets the Mutated environment (green haze, Tiberium spores and gas, the dimmed green light) when its ground is mutated: when at least 1 cell in 100 holds crystal ground or crystal cliffs, swamp, blue mold, Tiberium flora, veins or a veinhole. This picks most Firestorm missions and skirmish maps and the Tiberian Sun maps with large veinhole fields, in missions and skirmish alike. Snow maps keep the Tundra environment whatever they hold.

The count is taken once from the map as it is read, or as it was saved when a game is loaded. A map's own `[Weather] Environment=` and a generated map's `[RandomMap] Biome=` still decide first. It changes only what is drawn: nothing here touches the game, saves or the network.
