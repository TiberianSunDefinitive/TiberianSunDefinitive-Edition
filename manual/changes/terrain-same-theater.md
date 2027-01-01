---
title: Keep Tiberium trees active across maps in the same theater
category: fix
release: 26.12.21
targets:
- type: key
  id: SpawnsTiberium
  effect: changed
---

When two successive maps use the same theater, Tiberium trees now reload
missing artwork so they stay visible and can seed nearby cells. Existing
maps need no changes.
