---
title: Webbed infantry no longer repeat an animation
category: fix
release: 0.2.39
targets:
- type: system
  id: infantry-animation
  effect: changed
---

A soldier caught in a web while it was walking, firing or playing an idle animation kept repeating that animation in place until the web wore off. It now stands, or lies prone if it was prone, as soon as the animation ends.
