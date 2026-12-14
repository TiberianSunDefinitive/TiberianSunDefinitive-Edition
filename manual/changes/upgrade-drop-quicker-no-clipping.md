---
title: Upgrades come down in about half a second and no longer pass behind their own structure
category: fix
release: 26.12.15
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view's Modern HD look, an upgrade placed on a structure (a power turbine, an Upgrade Center's add-on,
a component tower's Vulcan, RPG or SAM) still appears above its place and is lowered onto it from the same height, but
the whole drop now lasts 0.6 seconds instead of 1.4. On its way down it is drawn in front of the parts of its structure
that stand behind its place: before, a power turbine coming down onto the front pad of the GDI power plant vanished
behind the plant's tower for part of the drop and reappeared on the pad. Parts in front of its place still cover it.
Only what is drawn changes: the upgrade works from the moment it is placed, as before.
