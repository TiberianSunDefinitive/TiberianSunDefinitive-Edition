---
title: Warn about cracked ice in words only
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Pointing at breakable ice no longer lays coloured diamonds on the ground, neither under the pointer, on cracked cells nearby nor at the destinations of a group move. The tooltip and the short warning beside the pointer stay, and the warning now also shows while a group move is previewed.
