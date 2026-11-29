---
title: Set ScaleMode, IntegerScaling and VSync from display options
category: feature
release: 0.2.0
targets:
- type: key
  id: ScaleMode
  effect: changed
- type: key
  id: IntegerScaling
  effect: changed
- type: key
  id: VSync
  effect: changed
---

The display options screen offers the frame filter, whole-pixel enlargement,
and wait-for-refresh settings that `sun.ini` already stored. Confirming the
dialog applies the filter and integer scaling at once, and turns the refresh
wait on or off without a restart.
