---
title: Shift-right-click cancels a production queue
category: feature
release: 0.2.0
targets:
- type: system
  id: sidebar
  effect: changed
- type: system
  id: production
  effect: changed
---

Holding Shift and right-clicking a cameo removes every queued copy of that
type and the object under construction when the click is on that type.
Without Shift, a right click still undoes one copy or holds a build in
progress.
