---
title: Give plateaus on random maps uneven outlines
category: fix
release: 26.12.21
targets:
- type: system
  id: map-generation
  effect: changed
---

The low plateaus of random maps are joined from two or three blocks of different size with stepped corners, so they no longer stand as plain rectangles. The full-height plateaus have their right angles cut back in steps, and a straight ramp approach no longer runs on into a long straight wall. Every plateau keeps its ramps.
