---
title: No 1999 pieces among the HD ground on maps with many pictures
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

A map with more different ground pictures than video memory holds, such as a Pacific Northwest random map, could run out of room for a moment after the view moved. Cliffs then stood there in their 1999 pictures. The game now keeps some room free ahead of the view.
