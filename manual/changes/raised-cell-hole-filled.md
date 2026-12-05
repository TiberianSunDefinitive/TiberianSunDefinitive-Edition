---
title: Fill the hole under a lone raised cliff piece
category: fix
release: 26.12.3
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

A map cell set two or more levels above every neighbour (a single cliff piece standing on flat ground) is drawn lifted, and in the GPU world view its spot on the ground below showed as a black diamond. GDI mission 10B has one beside the rocky ridge. That spot now draws the flat tile of a neighbour at the neighbour's height, behind everything else, the same way the GPU view already fills a cell sunk into a plateau. The stock maps hold 20 such cells.
