---
title: Make the Discord switches whole-game settings
category: feature
release: 26.12.2
targets:
- type: system
  id: v2-shell
  effect: changed
- type: system
  id: cncnet-lobby
  effect: changed
- type: key
  id: Status
  effect: added
- type: key
  id: Invites
  effect: added
- type: key
  id: AppId
  effect: added
---

The Discord status and Discord invites switches moved from the CnCNet group of the Online page to a DISCORD group on the Interface page of the options, with hover texts, so they can be reached in the menus and over a running match. They are saved under `[Discord]` (`Status`, `Invites`, `AppId`) in `SUN.INI` and, with the same values, under `[CnCNet]` (`DiscordStatus`, `DiscordInvites`, `DiscordAppId`) for the CnCNet client and earlier builds; the lobbies' settings windows still show and change the same two switches. A switch is on unless either section turns it off, so an old `SUN.INI` keeps its choice. Discord's overlay never depended on these switches or on CnCNet. A background test run still takes no part in Discord.
