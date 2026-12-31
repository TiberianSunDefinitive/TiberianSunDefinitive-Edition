---
title: Scripted campaign attack-waypoint teams keep staging cells and web fire
category: fix
release: 26.12.21
targets:
- type: system
  id: target-selection
  effect: changed
---

Computer-owned campaign teams ending a script on an attack-waypoint step now stay active on bare staging cells instead of dropping the step immediately, while human-owned teams still end the step on a bare cell so dropped rangers do not keep firing at empty ground. Scripted campaign attack-waypoint teams also keep stock web weapon targeting against plain non-bridge, non-cliff ground cells and non-immune allied infantry so cutscene paralysis triggers (such as Firestorm GDI 07's Reaper ambush) fire as authored.
