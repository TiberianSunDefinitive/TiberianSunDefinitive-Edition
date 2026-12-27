---
title: Keep the cliff whole beside the ends of narrow elevated bridges
category: fix
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
---

A narrow elevated bridge that ended beside a cliff could take cells out of it on a random map, which left a hole in the wall. The cliff now keeps them. A map with such a bridge can differ from the one the same seed gave before.
