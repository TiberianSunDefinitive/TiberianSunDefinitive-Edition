---
title: Work with the Discord overlay
category: feature
release: 26.11.17
targets:
- type: system
  id: cncnet-lobby
  effect: changed
---

The game now steps aside while the Discord overlay has the mouse and keyboard: it releases the mouse confinement, shows the system pointer, ignores clicks and key presses meant for the overlay, stops edge scrolling, and pauses a single player game until the overlay closes. The debug log records whether the overlay module is loaded, the renderer and presentation mode, and each change. The Discord status writes log lines for its connection. A new manual page, Discord overlay, covers setup and limits. Without the overlay module in the game, nothing changes.
