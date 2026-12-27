---
title: Let HD plants breathe and writhe and worn lamps flicker
category: feature
release: 26.12.20
targets:
- type: key
  id: Motion
  scope: terraintype
  effect: added
- type: key
  id: MotionAmount
  scope: terraintype
  effect: added
- type: key
  id: Flickers
  scope: terraintype
  effect: added
- type: format
  id: theater-control
  effect: changed
---

`Motion` and `MotionAmount` choose how the HD picture of a terrain object moves: it sways in the wind, breathes, writhes or stands still. Trunks, signs and containers no longer sway because they can burn, fungi and pods swell and settle, and the arms of changed ferns and roots snake. The `[Motion]` section of a theater's control file does the same for types whose rules every theater shares. In the Pacific Northwest theater a plant's shadow moves with it.

`Flickers=yes` lets a street lamp fail for a moment now and then at night.
