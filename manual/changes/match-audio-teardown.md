---
title: Menus no longer inherit a match's audio filters
category: fix
release: 26.11.4
targets:
- type: system
  id: audio-options
  effect: changed
---

Leaving a match by any route (win, loss, abandon, quit from the options screen,
a failed load or a dropped connection) now returns the sound to its menu state
through one shared step. Ion storm radio interference no longer stays on the
voices and music of the score, debrief and map screens after a campaign win or
loss, weather muffling and the ambient master level are cleared, and the effects
volume is restored when a radar movie or transmission was cut short while it
was ducking the sound.
