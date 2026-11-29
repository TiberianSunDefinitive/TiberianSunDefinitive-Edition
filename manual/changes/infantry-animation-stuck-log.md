---
title: Log infantry stuck in an animation
category: internal
release: 0.2.39
targets:
- type: system
  id: infantry-animation
  effect: changed
- type: key
  id: InfantryAnimLog
  effect: added
---

With Developer mode on, `[Developer] InfantryAnimLog=` (off by default, also a row on the Developer options page) writes a line to the debug log when an infantry soldier stays in the same non-idle animation for `InfantryAnimLogFrames=` game frames (default `300`, about 20 seconds at normal speed). The line gives the type, mission, animation number and frame, and the cell. Long walks, hovering jumpjets and webbed soldiers are not reported.
