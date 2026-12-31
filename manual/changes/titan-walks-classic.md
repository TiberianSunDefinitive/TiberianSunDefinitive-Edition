---
title: The 3D Titan walks like the original
category: fix
release: 26.12.21
targets:
- type: key
  id: Vehicle3DGait
  effect: changed
- type: system
  id: rendering
  effect: changed
---

The 3D Titan now takes the steps of the 1999 sprite and carries its hull level, where it used to sway and nod in a heavier walk. `[Video] Vehicle3DGait` takes the walk by name. A number saved by an earlier build is no longer read, so an old settings file gets the original walk too.
