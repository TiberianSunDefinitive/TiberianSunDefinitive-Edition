---
title: Let Discord see the game again while the Discord bridge is installed
category: fix
release: 26.12.13
targets:
- type: system
  id: v2-shell
  effect: changed
- type: system
  id: cncnet-lobby
  effect: changed
---

Since 26.12.6, a game with `Discord/discord-bridge.exe` installed sent its status only through the bridge, and the bridge sent it only after the Discord account was signed in. `Game.exe` no longer opened Discord's local pipe, so the game sent no status and opened no pipe until the account was signed in. `Game.exe` now opens the pipe and sends its status with its own process ID whether or not the bridge is installed; the bridge still handles the account, friends, in-game invites, room lobbies and matchmaking. Join requests are answered through whichever of the two they arrived on. An invitation that arrives before the rules are loaded (the game started from Discord) waits until they are. The debug log shows `Discord: pipe N opened` and `Discord: status sent` again, and `DiscordSocial: account <state> (...)` each time the account connection changes. Whether Discord's overlay then appears over the game is Discord's decision: it also needs the game in Discord's Registered Games with its overlay switch on, and no 16-bit colour compatibility setting on `Game.exe`.
