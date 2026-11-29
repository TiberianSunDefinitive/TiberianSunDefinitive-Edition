---
title: Extended unit voices and idle chatter
category: feature
release: 0.2.1
targets:
- type: system
  id: audio-options
  effect: changed
---

Infantry, civilians and many vehicles answer orders in a choice of voices, and
the original voice stays one of them. The player's own units also call out
sightings, hits, kills, friendly fire, a fallen comrade, crushes, promotions and
leaving the factory. Idle infantry and civilians on screen talk now and then,
alone or in short exchanges with the units standing next to them, and civilians
panic when fighting comes close. Each unit keeps one voice for life, for every order and call-out: the original
voice or one Renegade voice, so a squad has several voices and nobody answers in two. Only units the player can see speak. The lines are Command &
Conquer: Renegade recordings listed in `CHATTER.INI` and played from `Chatter\`; a
line without a file is skipped.

The Voices group of the Audio options page has an Extended unit voices toggle
(`ExtendedUnitVoices`, command responses and call-outs), an Idle chatter toggle
(`IdleChatter`, idle lines and exchanges) and a Chatter level slider
(`ChatterVolume`, 0 to 1, for call-outs and idle lines), all in the `[Audio]`
section of `SUN.INI`. Without the keys both toggles are on and the level is 1.
With both toggles off, units speak only their original lines.
