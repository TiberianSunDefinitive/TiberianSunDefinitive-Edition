---
title: Show each tour territory's battlefield before deploying
category: feature
release: 0.2.0
targets:
- type: system
  id: world-domination
  effect: changed
---

The tour screen's info panel shows the selected territory's generated
battlefield with its start positions. Missing previews are made in the
background from the main menu on, contested territories first, without
slowing the tour's map, and kept in `Cache\Previews` until the territory's
settings or the generator change.
