---
title: Building select sounds
category: feature
release: 0.2.1
targets:
- type: system
  id: audio-options
  effect: changed
---

Selecting one of your own structures plays a short, quiet sound that tells you what
it is: a hum for power, machinery for factories and refineries, bleeps for radar and
tech, a servo for defences, a clank for walls. The sounds are Command & Conquer:
Renegade recordings in `BuildingSounds\`, mapped by structure in `BUILDSEL.INI`.
A box-selected group plays once. The Voices group of the Audio options page has a
Building select sounds toggle (`BuildingSelectSounds` in `[Audio]` of `SUN.INI`, on
without the key).
