---
title: A deployed vehicle keeps its voice across a saved game
category: fix
release: 26.12.13
targets:
- type: format
  id: save-games
  effect: changed
---

A deployed vehicle keeps the voice it had as a vehicle, but the voice was not saved: after loading a game the deployed structure spoke with another voice, and so did the vehicle when it undeployed. The voice is now saved with each unit and structure (save format 0x000246). A game saved by an earlier release loads as before, with each object choosing its voice from its own number.
