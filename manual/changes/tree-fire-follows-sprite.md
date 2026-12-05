---
title: Tree fires burn on the tree's own shape
category: fix
release: 26.12.1
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view's true-colour look a burning tree no longer grows a pile of stacked flame sprites. The fire is drawn on the
tree itself: a burn front spreads over the tree's own pixels from where it was lit (the side facing the burning neighbour or the
blast, otherwise its foot), climbing faster than it spreads sideways, and the art behind it burns, chars to charcoal and ash and
glows with embers. A few short tongues of flame rise from the crown's top edge where the front has reached it, with sparks and
smoke above. As the fire dies down the parts lit first go out first; the char stays on the tree, and its embers cool for about
half a minute after the fire. The fire's glow and light still follow how much of the tree burns. The fire itself, its length and
its damage are unchanged.
