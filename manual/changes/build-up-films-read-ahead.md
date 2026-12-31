---
title: Build-ups are read before the structure is placed
category: fix
release: 26.12.21
targets:
- type: system
  id: building-animations
  effect: changed
---

The first structure of a kind could stop the game for a moment, because the pictures of its build-up were read from the disk in the middle of a step. They are now read in the background from the moment production starts, or, for what a vehicle can unfold into, from the moment that vehicle is ordered. The game never waits for them: a build-up that is still being read shows its original pictures until it is there. The number of build-up frames and their speed do not depend on it.
