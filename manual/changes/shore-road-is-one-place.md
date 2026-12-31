---
title: Stop laying a second road beside a shore road
category: fix
release: 26.12.21
targets:
- type: system
  id: map-generation
  effect: changed
---

The two ends of a shore road on a random map count as one place now, for the road itself joins them. The generator took them for villages without a link and led another road along the first one, a few cells beside it.
