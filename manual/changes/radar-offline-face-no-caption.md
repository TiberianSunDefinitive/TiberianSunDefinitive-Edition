---
title: The offline radar face keeps its grid inside the corner brackets and shows no caption
category: feature
release: 26.12.17
targets:
- type: system
  id: v2-hud
  effect: changed
---

When there is no radar (no radar building, low power or jamming), the radar pane shows the side's emblem on a
dark grid face. The grid, its sweep and the horizon line are now clipped to the rectangle the four pulsing corner
brackets span, so the lines no longer run out to the edge of the pane. The brackets stay as they were and the
emblem stays centred at its old size. The small caption that named the cause ("LOW POWER", "JAMMED", "NO SIGNAL")
is gone: the face carries no text for any cause. The transmission window's end screen keeps its look.
