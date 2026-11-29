---
title: Retire Sniper Arena and Musical Chairs and disable Tacitus Fragments
category: feature
release: 26.11.6
targets:
- type: system
  id: starting-forces
  effect: changed
---

Sniper Arena and Musical Chairs are cancelled. Neither is in the skirmish, LAN or CnCNet mode lists, and their `[SniperArena]` and `[MusicalChairs]` sections are gone from `MODES.INI`. Proximity uncloaking (`ProximityReveal=` and `ProximityRevealStill=` in `[General]`) is removed with Sniper Arena, and the rule files `SNIPER.INI` and `MUSCHAIR.INI` are no longer read. The `MusicalChairs=` mode key is ignored. The Musical Chairs code stays in the engine because saved games carry its state, but nothing can start it. The campaign and the World Domination Tour never used either mode.

Tacitus Fragments is disabled, not removed. Its `[TacitusFragments]` section stays in `MODES.INI` and its code stays in the engine, but the mode list skips it. Setting `TACITUS_FRAGMENTS_ENABLED` to true in `code/gamemode.cpp` offers it again.

A lobby setting, saved game, recording or `[HostGame]` entry in `SUN.INI` that names one of the three modes now plays the standard game, and a mode number from a host that is out of range is read as the standard game.

The match identity hash covers `MODES.INI`, so every player in a match needs the same file.
