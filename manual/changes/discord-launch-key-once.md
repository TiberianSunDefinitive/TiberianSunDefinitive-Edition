---
title: Write the Discord launch command only when it changed
category: fix
release: 26.11.20
targets:
- type: key
  id: DiscordInvites
  effect: changed
---

With `[CnCNet] DiscordInvites=1`, the game registers the command Discord uses to start it from a friend's Join. It now reads the stored command first and writes the registry keys only when the stored command differs from the running `Game.exe`.
