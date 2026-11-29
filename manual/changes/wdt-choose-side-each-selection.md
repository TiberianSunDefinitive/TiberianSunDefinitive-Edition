---
title: Choose a tour side and continent before every map
category: feature
release: 0.2.0
targets:
- type: system
  id: world-domination
  effect: changed
---

The tour asks which side and which continent to fight for before
each territory selection. The last choices are still written to the
history file, but a later visit does not reuse them silently.
Picking a different continent starts a new front on that map.
