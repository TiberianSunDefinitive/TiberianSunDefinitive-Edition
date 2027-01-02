---
title: Generated Tokyo maps have denser city blocks
category: fix
release: 26.12.21
targets:
- type: system
  id: map-generation
  effect: changed
---

The generator fills more gaps between buildings while leaving traffic lanes open. Generating a Tokyo map from an earlier seed can produce a different layout.
