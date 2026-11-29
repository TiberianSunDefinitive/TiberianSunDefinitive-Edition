---
title: Play a campaign mission's own song first and keep the original score numbers
category: fix
release: 26.11.17
targets:
- type: format
  id: theme-ini
  effect: changed
---

A single-player mission now opens with the song its map names (`Theme=` under `[Basic]`, used by the Firestorm missions), and a Play Music trigger or team script plays its song when it fires. A song already playing is left alone instead of starting again, and the playlist carries on after the song. Nothing is forced when the music volume is zero, the song's file is missing, or the song was taken out of the playlist. Skirmish and multiplayer are unchanged.

The scores the original game defined, Tiberian Sun's and Firestorm's, keep their original numbers whatever a `THEME.INI` or `THEME01.INI` numbers its own entries. A `THEME01.INI` that renumbered the list, or left out the Firestorm scores, used to make `Theme=` names unknown and Play Music triggers play the wrong song. The ion storm ambient score now plays during a storm, as in the original.
