---
title: Burning trees char and shed embers instead of showing flames
category: fix
release: 26.12.2
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view's true-colour look a burning tree no longer shows flames on its picture or tongues of flame above its
crown. The burn still spreads over the tree from where it was lit and the art behind it darkens to charcoal and ash, with a few
slowly glowing ember specks where it burns. Instead of quick bright sparks, warm embers drift up off the crown, float downwind,
cool from amber to red and go out; the smoke column above the tree is as before. The fire's glow and light, its length and its
damage are unchanged.
