---
title: Add data-driven MOUSE.INI cursor definitions
category: feature
release: 26.12.18
targets:
- type: format
  id: mouse-ini
  effect: added
---

`MouseClass::CursorRegistry` loads optional `[MouseTypes]` entries from `MOUSE.INI` at startup and on side archive reloads. Entries configure normal and small frame ranges, separate animation rates, and named or numeric hotspots while keeping stock defaults intact, guarding missing or out-of-range frames in both `MouseClass` and `wincursor.cpp`, and preserving `VectorCursor` rendering for untouched stock cursors.
