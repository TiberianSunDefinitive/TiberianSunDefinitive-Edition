---
title: Load saved games during a mission again
category: fix
release: 26.12.20
targets:
- type: format
  id: save-games
  effect: changed
- type: command
  id: QuickLoad
  effect: changed
- type: key
  id: AutoSaveMinutes
  effect: changed
---

A saved game can be loaded during a mission or a skirmish again, from the options menu and with Quick Load. The lists there show the saves of the same playthrough. A game saved by 26.12.19 or an earlier release belongs to no playthrough, so it is listed from the main menu only.

A match between several machines that was saved while the marker of a move order was on the map can be loaded on every machine. Changing "Auto-save" in the options during such a match no longer moves that machine's automatic saves to other frames than everybody else's.
