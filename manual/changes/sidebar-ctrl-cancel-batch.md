---
title: Add Ctrl right-click batch cancellation for sidebar queues
category: feature
release: 26.12.18
targets:
- type: command
  id: fixed:ctrl-cancel-five
  effect: added
---

Right-clicking a sidebar cameo while holding `Ctrl` cancels up to five queued or held copies, bounded by `ProdBatch::MAX_OUTLIST_BATCH` (`64`). Holding `Shift` takes precedence and cancels all copies. Mirror-queue abandon sends respect the bounded batch count.
