---
title: Fix the cell pattern in the light over Tiberium fields
category: fix
release: 26.11.6
targets:
- type: key
  id: LightBlending
  effect: changed
---

In the GPU world view, the light a Tiberium field throws on the ground showed hard-edged, cell-shaped patches of brighter ground. A field's light is now one smooth, soft-edged pool that follows the field's outline loosely, with no cell or diamond edges at any zoom, in every Glow lights style.
