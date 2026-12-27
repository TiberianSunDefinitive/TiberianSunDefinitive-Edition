---
title: Load maps up to 999 cells in width plus height
category: fix
release: 26.12.20
targets:
- type: key
  id: Size
  scope: scenarios
  effect: changed
- type: format
  id: scenario-terrain
  effect: changed
---

A scenario loads only when its `Size=` gives a width and a height of at least 1 that together come to at most 999. Before, a map past 511 was read beyond the end of the game's cell table. Every map that ships with the game is smaller.

Writing a map no longer depends on the screen resolution. The terrain and preview packs had only as much room as one screen of pixels, too little for a large map at a low resolution.

Saved games of earlier releases still load.
