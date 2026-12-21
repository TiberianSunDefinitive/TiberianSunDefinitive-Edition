---
title: Show distinct cursor for visible engineer damage entry
category: feature
release: 26.12.18
targets:
- type: system
  id: capture
  effect: changed
---

Visible `ACTION_DAMAGE` targets display `MOUSE_DEMOLITIONS` instead of `MOUSE_NORMAL`, distinguishing engineer damage entry from `ACTION_CAPTURE` (`MOUSE_ENTER`) and `ACTION_GREPAIR` (`MOUSE_GREPAIR`). Shrouded `ACTION_DAMAGE` cells keep `MOUSE_NORMAL`.
