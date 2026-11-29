---
title: Show the game on the player's Discord profile
category: feature
release: 0.2.8
targets:
- type: system
  id: cncnet-lobby
  effect: changed
---

With the Discord app running on the same machine, the player's Discord profile shows what they are doing: in the menus, setting up a skirmish, in a network or CnCNet lobby, on the World Domination Tour map, or in a match with its kind, mode, map or mission name and the time since it started. The status is taken down when the game closes. Only the activity text and start time go to the local Discord app; no player name, file path or network address is sent.

The "Show detailed status in Discord" switch on the Online page turns it off. `[CnCNet] DiscordAppId` in `SUN.INI` overrides the built-in application ID.
