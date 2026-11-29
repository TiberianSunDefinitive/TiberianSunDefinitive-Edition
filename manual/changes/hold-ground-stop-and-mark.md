---
title: Keep hold ground through Stop and mark held units
category: fix
release: 26.11.8
targets:
- type: command
  id: HoldGround
  effect: changed
- type: command
  id: StopObject
  effect: changed
---

Stop no longer turns a unit that is holding ground into a plain guard; it keeps holding. Units holding ground now show a small yellow `H` to their owner. This changes the simulation under the Definitive rules.
