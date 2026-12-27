---
title: Refuse saved games that cannot be read
category: fix
release: 26.12.20
targets:
- type: format
  id: save-games
  effect: changed
- type: command
  id: QuickLoad
  effect: changed
---

A saved game that is damaged, or that names something the game does not have, is not loaded, and `Error loading game!` appears. When a file cannot be read to its end, the mission or match being played is over as well: the game returns to the main menu unless another save is picked.
