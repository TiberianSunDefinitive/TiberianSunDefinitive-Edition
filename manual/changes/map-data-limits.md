---
title: Hold a map's data to the limits of the game
category: fix
release: 26.12.20
targets:
- type: key
  id: Upgrades
  effect: changed
- type: key
  id: VoxelIndex
  effect: changed
- type: key
  id: Image
  scope: aircrafttype
  effect: changed
- type: format
  id: scenario-terrain
  effect: changed
- type: format
  id: vxl-hva
  effect: changed
- type: action
  id: TACTION_1_SPECIAL
  effect: changed
- type: action
  id: TACTION_FULL_SPECIAL
  effect: changed
- type: action
  id: TACTION_DO_EXPLOSION
  effect: changed
- type: action
  id: TACTION_METEOR_IMPACT
  effect: changed
- type: action
  id: TACTION_METEOR_SHOWER
  effect: changed
- type: mission
  id: TMISSION_TEAMCHANGE
  effect: changed
- type: mission
  id: TMISSION_SCRIPT
  effect: changed
- type: mission
  id: TMISSION_DO
  effect: changed
- type: mission
  id: TMISSION_PLAY_SPEECH
  effect: changed
- type: mission
  id: TMISSION_ATTACK_BUILDING_WITH_PROPERTY
  effect: changed
- type: mission
  id: TMISSION_MOVETO_BUILDING_WITH_PROPERTY
  effect: changed
---

`Upgrades=` above 3 is read as 3, a tile type the theater does not have is clear ground, and a trigger action or a team script line that names a list position which does not exist does nothing. `VoxelIndex=` past the model's last section draws nothing, a motion file shorter than its header says does not load, and an artwork name with a folder or a drive in it finds no file.

The maps and models that ship with the game are all within these limits. A map whose preview or converted copy was started twice and never finished is left without one until its file changes or a new release is installed.
