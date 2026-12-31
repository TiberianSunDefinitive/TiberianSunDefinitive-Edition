---
title: The light tower's pool stays with its beam at a cliff
category: fix
release: 26.12.21
targets:
- type: system
  id: rendering
  effect: changed
---

When the spotlight of a light tower crossed a cliff, its pool jumped from the plateau to the ground below at once, while the beam followed over a cell's width. The two now go down and up together.
