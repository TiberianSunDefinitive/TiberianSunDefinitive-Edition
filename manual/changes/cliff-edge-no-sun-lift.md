---
title: Sun shadow scaling no longer brightens cliff edges above source art
category: fix
release: 26.11.27
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view, terrain sun shadow adjustment clamped `sun_f` above `1.0`, which lifted ground brightness into a bright strip along sun-aligned cliff bases at night and under overcast skies. Both the terrain shader and the shadow helper now clamp the factor at `1.0`.
