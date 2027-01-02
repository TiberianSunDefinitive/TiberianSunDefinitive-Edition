---
title: Restore roadside gas stations from Tech Mech Bay role
category: fix
release: 26.12.21
targets:
- type: system
  id: map-generation
  effect: changed
- type: system
  id: capture
  effect: changed
---

The roadside gas stations (`ABAN16` and `CITY19`) no longer carry Tech Mech Bay behavior, capture flags, or passive map-wide vehicle repair. They remain visible on maps and in the editor as ordinary civilian roadside buildings, while the OLL repair pad (`CAMACH`) serves as the Tech Mech Bay.
