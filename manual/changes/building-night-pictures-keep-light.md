---
title: Lit windows of civilian buildings no longer dim when zoomed out
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Damaged and civilian buildings that keep their night lights in a separate picture lost a part of that light when zoomed out, because the black between the pieces of the picture was mixed into its smaller versions. Only what the building wears counts now, as it already did for its paint.
