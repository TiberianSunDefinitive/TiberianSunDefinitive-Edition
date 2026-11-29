---
title: Hovering jumpjet infantry keep the flying sprite
category: fix
release: 0.2.39
targets:
- type: system
  id: infantry-animation
  effect: changed
---

A jumpjet soldier that is in the air but not travelling, such as one that took off to hover near a hostile structure, now shows its hover sequence until it lands. Before, it was drawn with its standing frames in the air.
