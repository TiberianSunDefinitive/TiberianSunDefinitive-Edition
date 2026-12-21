---
title: Add data-driven ACTION.INI cursor mappings
category: feature
release: 26.12.18
targets:
- type: format
  id: action-ini
  effect: added
---

`MouseClass::ActionRegistry` loads optional `[ActionTypes]` mappings from `ACTION.INI` after `MOUSE.INI` at startup and on side archive reloads. Entries override normal and shroud cursors or register display-only custom actions while keeping default mappings, `MoveToShroud`, and `Mouse_Left_Release` order handling unchanged.
