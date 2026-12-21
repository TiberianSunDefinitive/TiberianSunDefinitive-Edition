---
title: Add configurable moving and idle unit wake animations
category: feature
release: 26.12.18
targets:
- type: key
  id: WakeAnim
  effect: added
- type: key
  id: WakeAnimRate
  effect: added
- type: key
  id: IdleWakeAnim
  effect: added
- type: key
  id: HideWakeWhenCloaked
  effect: added
---

Unit art sections accept `WakeAnim`, `WakeAnimRate` (default `10`), `IdleWakeAnim`, and `HideWakeWhenCloaked` (default `no`). Animation lookups use `AnimTypeClass::From_Name` without mutating the animation heap. Attached idle wakes adopt existing matching animations to prevent duplicates and clean up on moving, bridge, land, airborne, cloaked (when hidden), limbo, detach, and destruction paths.
