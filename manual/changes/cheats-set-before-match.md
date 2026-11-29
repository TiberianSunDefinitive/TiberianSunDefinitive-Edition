---
title: Set cheats before a match only
category: feature
release: 0.2.0
targets:
- type: system
  id: v2-shell
  effect: changed
---

The cheats are set in the options screen opened from the main menu. A skirmish
or campaign mission takes them once, when it starts; the in-game options screen
shows the match's cheats read only, and changing `[Cheats]` in `SUN.INI` during
a match has no effect until the next one. A loaded save resumes with the cheats
it was saved with. A skirmish played with cheats no longer counts toward the
main menu's played, won, lost and streak figures.
