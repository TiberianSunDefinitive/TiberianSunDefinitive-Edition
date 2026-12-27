---
title: Go on with sounds after a saved game is loaded
category: fix
release: 26.12.20
targets:
- type: format
  id: save-games
  effect: changed
- type: action
  id: TACTION_PLAY_SOUND_AT
  effect: changed
- type: key
  id: AmbientSound
  scope: aircrafttype
  effect: changed
- type: key
  id: AmbientSound
  scope: animtype
  effect: changed
---

A sound that plays at a structure or another object goes on after a saved game is loaded, whether a map's trigger started it or the `AmbientSound` of its type.
