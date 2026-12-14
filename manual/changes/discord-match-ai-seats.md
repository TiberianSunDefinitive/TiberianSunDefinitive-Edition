---
title: Allow AI players in a Discord match room
category: fix
release: 26.12.13
targets:
- type: system
  id: cncnet-lobby
  effect: changed
---

A room made by DISCORD MATCH has two seats, one for each matched player, so ADD AI was greyed out once both had joined. In such a room the host can now add AI players up to the game mode's player limit; each one past the second seat raises the room's limit by one, and removing that AI gives the seat back, so the room never gains a free seat for a stranger. Other rooms keep the size the host chose.
