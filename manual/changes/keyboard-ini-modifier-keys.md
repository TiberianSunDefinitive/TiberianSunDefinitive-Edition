---
title: Read and write modifier keys in KEYBOARD.INI
category: feature
release: 26.12.18
targets:
- type: format
  id: keyboard-ini
  effect: changed
---

`Init_Hotkeys` reads `ForceMove`, `ForceAttack`, `Select`, and `QueueMove` from `[Hotkey]` in `KEYBOARD.INI` into both modifier slots while rejecting zero, negative, out-of-range, and modifier-only values. Both keyboard editors write all four entries on save and reset modifier keys before reloading `Init_Hotkeys`.
