---
title: Added IronCurtainFlashRate global rule
category: feature
release: 26.12.18
targets:
- type: key
  id: IronCurtainFlashRate
  effect: added
---

Adds `[AudioVisual] IronCurtainFlashRate=` (default `8` frames) to set how rapidly Iron Curtain visual pulse phases advance. Non-positive values clamp safely to `1`.
