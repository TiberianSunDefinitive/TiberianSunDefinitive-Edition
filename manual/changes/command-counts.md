---
title: Count every player's commands for actions per minute
category: feature
release: 0.2.13
targets:
- type: format
  id: save-games
  effect: changed
---

The game counts each player's commands as they are carried out: orders to units, production, placing, selling, repairs, super weapons and the like, with an order given to a whole selection counted once. Every machine in a network game holds the same counts, and saves carry them, as a total and per game minute, so actions per minute can be shown. Counting changes nothing in play.
