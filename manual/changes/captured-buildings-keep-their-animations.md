---
title: Captured and garrisoned buildings keep their animations as their own
category: fix
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

When a building was captured, garrisoned or cloaked, its animations lost track of the building they belong to. On Tokyo houses held by soldiers the flat neon picture was then drawn over the banner. The animations now stay with their building until it is gone. Only the picture changes.
