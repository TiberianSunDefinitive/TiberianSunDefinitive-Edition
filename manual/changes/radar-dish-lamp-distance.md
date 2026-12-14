---
title: The radar dish is lit by its true distance from a lamp
category: fix
release: 26.12.13
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view the turning dish of the radar and other animated parts drawn over a structure are now lit as part of that structure. Before, the light pass saw them as ground lying behind the building, so a light post in front of the radar left the dish dark, and a post behind the radar lit the dish as if it stood beside it. The animation now marks its pixels, and the light pass places them on the structure that owns them.
