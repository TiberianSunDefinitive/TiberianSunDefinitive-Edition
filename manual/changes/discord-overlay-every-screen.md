---
title: Keep Discord's in-game overlay working across menus, cutscenes and modal dialogs
category: fix
release: 26.12.4
targets:
- type: system
  id: v2-shell
  effect: changed
- type: system
  id: multiplayer-movies
  effect: changed
- type: system
  id: rendering
  effect: changed
---

Fixed gaps that kept Discord's injected or out-of-process overlay from opening, receiving frames, or holding input cleanly outside active tactical battles. V2 shell menus and lobbies now stay responsive when Discord's out-of-process overlay holds focus while holding clicks, drags, tooltips and key presses away from menu controls; `DiscordOverlayHost.exe` and child focus inside topmost Discord overlay windows are recognized; cutscenes, briefings and legacy modal/network dialogs now pump overlay state and 30 Hz present keepalives and block overlay input from skipping cutscenes; mouse recapture after closing an overlay no longer drops across screen transitions; and startup registers Rich Presence immediately after video initialization.
