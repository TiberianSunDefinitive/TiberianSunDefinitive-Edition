---
title: Idle turret sweeps and gun lifts for turreted vehicles
category: feature
release: 26.12.1
targets:
- type: system
  id: v2-shell
  effect: changed
---

Two idle motions join the subtle set of the vehicle idle animations. `sweep` turns the turret slowly out to one side, across to the other and back; `lift` raises the gun a few degrees and lowers it again, the barrel where the model has one and the whole turret otherwise. The Mammoth Tank, Titan, Disruptor, Tick Tank, Hover MLRS and the Abandoned War Factory's turreted vehicles play them. It is drawing only: the turret's real facing is untouched, and a target or order ends the motion at once, so the gun turns from its true facing.
