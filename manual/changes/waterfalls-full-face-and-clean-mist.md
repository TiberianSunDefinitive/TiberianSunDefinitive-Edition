---
title: Waterfalls stay bright across the whole face and keep spray over the pool
category: fix
release: 26.12.4
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view, falling water on upright waterfall faces stays bright across the entire width of the falls instead of darkening over the right third beside the rock edge, and uses a tight vertical water test that stops cliff shade bleed without dulling neighbouring foam. Waterfalls also keep their soft white lip foam even where the crest meets dry rock or shore diamonds, instead of misreading the white water lip as a dry bank. At the foot of a fall, spray plumes track wet plunge cells over the pool and fade out smoothly rather than leaving a faint circular ring across dry cliff walls. It changes only what is drawn.
