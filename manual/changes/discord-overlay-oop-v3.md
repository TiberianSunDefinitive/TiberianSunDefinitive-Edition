---
title: Work with Discord's out-of-process overlay
category: fix
release: 26.12.0
targets:
- type: system
  id: cncnet-lobby
  effect: changed
---

Newer Discord versions draw their in-game overlay from a window of their own instead of loading a module into the game, so the game's overlay hand-off never saw it. When a topmost Discord window over the game takes the focus, the game now hands the mouse and keys to it, keeps its sound and music playing (the music streams stay fed), pauses a single player or skirmish game as before, and takes the mouse back when the focus returns. If the overlay closes while another program has the focus, the sound is suspended as for any other program. With the older injected overlay the game keeps presenting about 30 times a second while paused, and right clicks, the mouse wheel and held keys no longer reach the game while the overlay is open. Whether the overlay shows at all is decided by Discord: see the Discord overlay page.
