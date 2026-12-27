---
title: Check the base's reach again as a structure is placed
category: fix
release: 26.12.20
targets:
- type: system
  id: production
  effect: changed
- type: system
  id: base-adjacency
  effect: changed
- type: key
  id: Adjacent
  effect: changed
---

A structure placed at the moment the base loses its reach to the spot, because the last structure beside it falls, stays ready in the sidebar. An `Adjacent=` larger than the map reaches all of it.
