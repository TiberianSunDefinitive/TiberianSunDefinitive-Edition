---
title: Keep depth and alpha pan origins inside the buffer
category: fix
release: 0.2.0
targets: []
---

Scrolling at large resolutions no longer derives the depth or alpha pan origin
from address wrap that can land on the discard word. That path wrote a poison
offset back into `SurfaceOffset`, then filled past the surface. Pan now folds
the origin as a byte index in range, and `Set` refuses runs that leave the
buffer.
