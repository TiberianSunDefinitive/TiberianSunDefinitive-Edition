---
title: Add the Tacitus Fragments game mode (prototype)
category: feature
release: 0.2.16
targets:
- type: system
  id: starting-forces
  effect: changed
- type: format
  id: save-games
  effect: changed
---

Tacitus Fragments is a skirmish and network mode in which every player starts at tech level 1. Five fragments of the Tacitus (seven with five or more players) lie on the map. A ground unit that moves onto one carries it at 75% speed and cannot cloak; carried next to a construction yard of its team, the fragment is stored and the team's tech level rises a step (1, 3, 5, 7, 9, 10 with five fragments). A carrier that is lost drops its fragment. An enemy unit that stands next to a store for 6 seconds takes a fragment out, and a store that is destroyed, sold or captured drops all of its fragments. A lower level cancels production above it with a refund and pauses super weapons above it. A team that stores every fragment wins after a 90-second decoding countdown. The MCV is available from tech level 7 in this mode.

The mode is `[TacitusFragments]` in `MODES.INI` (`TacitusFragments=yes`); its values are in `[TacitusFragments]` of `TACITUS.INI` beside the game (`Ladder5=`, `Ladder7=`, `RaidSeconds=`, `DecodeSeconds=`, `CarrierSpeed=`). Saves carry the mode's state; saves made before it load with the mode not started.
