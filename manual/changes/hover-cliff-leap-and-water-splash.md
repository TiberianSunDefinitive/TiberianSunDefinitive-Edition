---
title: Hover units hop down cliffs and land on water with splashes
category: feature
release: 26.12.4
targets:
- type: key
  id: CliffLeap
  effect: changed
---

Hover locomotion now participates in cliff leaping alongside wheeled and tracked drives. Hover units configured with `CliffLeap=` can route down cliffs onto clear ground, ice, or shallow/deep water (while strictly ground-bound drives remain blocked from wet landings by their movement zone), preserve hover cushion altitude on launch and touchdown, and raise a wake splash instead of landing dust over water.
