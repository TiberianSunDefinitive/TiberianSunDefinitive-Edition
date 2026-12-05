---
title: Log what keeps Discord's overlay from reaching the game
category: feature
release: 26.12.1
targets:
- type: system
  id: cncnet-lobby
  effect: changed
---

At startup the debug log's `Overlay:` lines also say whether the game runs as administrator and which Windows
compatibility layers are set on `Game.exe` for the user and for the machine. A layer that works against
Discord's overlay (run as administrator, a reduced colour or 640x480 mode, the 8/16-bit sync shim, an old
Windows version mode) gets its own line naming it, so it can be cleared under the file's Properties,
Compatibility.
