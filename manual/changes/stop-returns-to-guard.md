---
title: Stop puts a unit holding ground back on guard
category: fix
release: 26.11.11
targets:
- type: command
  id: HoldGround
  effect: changed
- type: command
  id: StopObject
  effect: changed
---

Stop no longer keeps a unit on hold ground; it puts the unit on plain guard, as it did before release 26.11.8. The small yellow `H` under a held unit stays.
