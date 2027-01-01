---
title: Recolor a house in place with a trigger action
category: feature
release: 26.12.21
targets:
- type: action
  id: TACTION_CHANGE_HOUSE_COLOR
  effect: added
---

Trigger action `140` (`TACTION_CHANGE_HOUSE_COLOR`) switches the trigger's
owning house to a named `[Colors]` scheme (or zero-based `[Colors]` index) in
place, refreshing structures, attached animations, units, radar, and HUD
without transferring ownership or cancelling orders. Existing maps need no
changes.
