---
title: Paged video options and synchronized EVA radar offline state
category: fix
release: 26.12.5
targets:
  - type: system
    id: v2-hud
    effect: changed
---

Splits the Video options dialog across two pages and exposes controls for `SunShadingStrength`, `LowPowerInterference`, `IsoSort`, and `RenderFPS` ("Monitor" or FPS caps), while synchronizing the v2 HUD radar offline panel and key hints accurately with the active house and keybindings.
