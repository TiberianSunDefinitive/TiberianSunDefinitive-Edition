---
title: Wheeled vehicles finish their turn in a loaded game
category: fix
release: 26.12.20
targets:
- type: system
  id: movement-and-terrain
  effect: changed
---

A wheeled vehicle that was turning on the spot when a game was saved stopped the turn at the load and planned it anew. It now carries on where it was. Saves carry the turn from save format `0x000279`. Older saves still load; a game saved by this version does not load in an earlier one. This changes the simulation after such a load.
