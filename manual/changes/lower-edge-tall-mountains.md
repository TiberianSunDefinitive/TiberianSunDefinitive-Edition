---
title: Tall mountains keep their tops at the lower edge of the view
category: fix
release: 26.12.20
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

A mountain or cliff whose foot lay more than 28 rows of cells below the view lost its upper part there, though it reached into the picture. The view now looks as far down as the tallest ground of the map can reach, so nothing is cut off while scrolling.
