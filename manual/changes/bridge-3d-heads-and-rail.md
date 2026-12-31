---
title: Clear joints on elevated bridges
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The edge of each bridge section stops where the next section begins, so it no longer draws a line across the road. Rock stays beside the west and north ends of the bridge. On wide railway bridges, the track runs onto land without casting a shadow across itself.
