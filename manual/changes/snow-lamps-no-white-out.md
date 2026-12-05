---
title: Light posts no longer bleach snow to flat white
category: fix
release: 26.12.3
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The light of a light post (and other structures that light the ground around them) turned bright snow and Tiberium into flat white patches with steps along the cell edges, most visible on snow maps. The ground now brightens smoothly and keeps its texture: the light eases off as it nears white instead of clipping, and roads and paths lift with the snow around them.
