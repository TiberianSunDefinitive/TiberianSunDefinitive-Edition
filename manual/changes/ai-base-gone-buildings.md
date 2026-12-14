---
title: Computer players finish off the last buildings of a base
category: fix
release: 26.12.14
targets:
- type: system
  id: ai-team-execution
  effect: changed
---

A computer player no longer gives up on an enemy base it has found while one of that base's buildings it knows about still stands, or while part of the base's area has not been seen since its last building there was destroyed: its teams go for the remaining building, or look over the unseen part of the area, before the base counts as gone. Campaign missions play as before.
