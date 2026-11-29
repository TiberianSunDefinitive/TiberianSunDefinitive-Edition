---
title: Smooth animation in the GPU world view
category: feature
release: 26.11.14
targets:
- type: key
  id: SmoothStructureAnims
  effect: changed
---

With the GPU world view on and the Modern HD look, smoke, steam, building flames and glows fade from each art frame into the next at screen rate, smoke and flames attached to a moving unit follow its smoothed position instead of stepping, and a walking or crawling soldier's frame follows the distance it has moved. The art, its timing and the game are unchanged. `[Video] SmoothStructureAnims=` (default `yes`), now the row "Smooth animation" on the Video options page, turns all of it off, including the radar dish blend that the same key already controlled. The Classic look and the classic view ignore it.
