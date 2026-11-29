---
title: Scale menus to fill the window
category: fix
release: 0.2.0
targets:
- type: key
  id: Fullscreen
  effect: changed
---

The main menu, mission selection, campaign and skirmish score screens, and
campaign map selection render at 640 by 400 when the play resolution is
larger, then scale into the window. Play still uses `ScreenWidth` by
`ScreenHeight`. Leaving a match, and finishing the display options dialog
from the title screen, return to that menu size so the art is not left as a
small centered patch on the play frame.
