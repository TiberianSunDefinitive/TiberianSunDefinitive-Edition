---
title: Weapon, footstep and veinhole sounds
category: fix
release: 0.2.8
targets:
- type: system
  id: audio-options
  effect: changed
---

The money counter's tick no longer plays a second copy while the first is
still sounding, so overlapping ticks cannot add up into a louder pop. Light
Infantry play one round per shot, the Cyborg and the Harpy have their own gun
sounds, and a Definitive Vulcan tower plays its chaingun rounds over the
barrel spin. With Ambient sounds on, infantry on veins step on the ground
beneath with a wet squelch over it, cyborgs walk on servo motors and hydraulic
rams, and a veinhole monster has a low idle sound; when shot it gives a wet
hit, and it dies with a burst and a cry. In `SPATIAL.INI`, a `[WorldLoop]`
entry takes two optional fields after `Frames` (a shot sample played once per
volley over the loop, and its level), and a profile with `Effect=yes` plays at
the Effects volume instead of the ambient level.
