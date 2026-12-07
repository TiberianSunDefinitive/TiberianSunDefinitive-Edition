---
title: Zoomed-in Tiberium radiation and biome terrain ambience
category: feature
release: 26.12.4
targets:
- type: system
  id: audio-options
  effect: changed
- type: key
  id: EnvTibRadLevel
  effect: added
- type: key
  id: EnvChemRadLevel
  effect: added
- type: key
  id: EnvGullsLevel
  effect: added
---

Zooming in past `1.1x` now layers close-up terrain detail into the ambient soundscape: green and blue Tiberium fields add radioactive Geiger and crystal scintillation (`Env_TibRad`), swamp goop and crystal or blue mold ground add a toxic chemical radiation bed (`Env_ChemRad`), and daytime shorelines add coastal seagulls (`Env_Gulls`). Uncovered green goop swamps (`Env_Swamp`), water caves (`Env_Cave`), tree groves (switching between daytime birds and leaf breeze `Env_TreesDay` and night crickets `Env_TreesNight`), snow-theater ice sheets (`Env_Ice`), and desert sand expanses (`Env_Sand`) now emit positional terrain ambience while keeping shrouded cells silent.
