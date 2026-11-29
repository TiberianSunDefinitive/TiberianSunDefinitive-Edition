---
title: Hide stealthed structures from unallied houses
category: fix
release: 0.2.0
targets:
- type: system
  id: cloaking
  effect: changed
---

A structure that can hide, or that is already fading or hidden, is not drawn
for an unallied house: its body is left out of the tile cache, its attached
animations stay off, and the cells it occupies are repainted when it
disappears.
