---
title: The Construction Yard's crane fetches a crate
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The 3D Construction Yard's crane only rocked while something was being built. As in the original it now works once for every building that is placed: a crate comes out of the bay into the light, the grab sets it down on the pad, it opens around its steel, and the grab takes the empty crate back. GDI, Nod and unowned yards all do so, damaged and in snow.
