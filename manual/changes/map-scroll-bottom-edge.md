---
title: The view stops on the bottom edge of the playable area
category: fix
release: 0.2.38
targets:
- type: system
  id: map-visibility
  effect: changed
---

Scrolling to the bottom of a map now stops on the bottom tips of the last
playable row, as in the original game, instead of half a row past it. A map
smaller than the view is centred on its `LocalSize` area. The sides and the top
are unchanged.
