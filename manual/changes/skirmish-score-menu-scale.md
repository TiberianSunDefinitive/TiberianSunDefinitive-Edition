---
title: Scale the skirmish score screen
category: fix
release: 0.2.0
targets:
- type: system
  id: multiplayer-score-screen
  effect: changed
---

A skirmish or network score screen now drops to the 640 by 400 menu frame
before it draws, matching the campaign score and the title menus, so the art
fills the window instead of sitting as a centered patch on the play frame.
