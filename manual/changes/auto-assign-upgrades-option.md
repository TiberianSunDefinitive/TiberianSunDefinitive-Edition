---
title: Place Power Turbines and Upgrade Center plugs automatically
category: feature
release: 0.2.0
targets:
- type: key
  id: AutoAssignUpgrades
  effect: added
---

`[Options] AutoAssignUpgrades=` (default `yes`, also the "Auto-place upgrades" row in the Game options) places a finished Power Turbine or Upgrade Center plug on your least-upgraded matching building without a placement click, and greys its cameo while no building of yours has a free slot. A superweapon plug skips an Upgrade Center that already carries the same plug. Building placement now picks the BLD or DEF factory from the placement order itself, which fixes a multiplayer desync when a BLD and a DEF building were both ready.
