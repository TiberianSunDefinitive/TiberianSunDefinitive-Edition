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
battlefield with its start positions. Missing previews are made while the
screen is open, contested territories first, and kept in `Cache\Previews`
until the territory's settings or the generator change. Esc stops them for
that visit.
