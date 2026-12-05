---
title: Reflections reach high cliffs and every shore cell, and ice reflects faintly
category: fix
release: 26.12.3
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view some water cells drew no reflection and no waves: water at the foot of a cliff four levels high (the game counts it as rock for movement), water under a low bridge, and shore pieces that are not beach, such as the rocks among the open water tiles. They now take the water's waves and reflections like the water beside them. Reflections now reach twice as far up, so tall cliffs and high bridges are mirrored whole, and they fade out smoothly at the end of their reach and near the top of the view instead of stopping on a straight line. On ice the reflection is now faint and blurred, and it never moves with waves. It changes only what is drawn.
