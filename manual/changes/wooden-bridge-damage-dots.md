---
title: Damaged wooden bridges no longer show dark dots on their planks
category: fix
release: 26.12.20
targets:
- type: key
  id: DamageDetail
  effect: changed
---

In the GPU world view, the cracks and char on a damaged wooden bridge broke up into single dark pixels wherever the pattern turned from one plank direction to the other. The two directions now blend there. Wooden buildings, fences and trees use the same damage look and change with it.
