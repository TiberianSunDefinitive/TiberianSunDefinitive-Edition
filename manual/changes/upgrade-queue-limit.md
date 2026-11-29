---
title: Limit plug-in upgrade orders to free host slots
category: feature
release: 0.2.1
targets:
- type: system
  id: production
  effect: changed
---

Under the Definitive rules a plug-in upgrade, any structure with `PowersUpBuilding=`
such as the Power Turbine, an Upgrade Center node or a component tower weapon, cannot
be ordered once the copies in production, queued or awaiting placement fill every free
slot on the player's standing hosts of that type. Its cameo greys with "No slot". When
a host is lost or sold, queued copies beyond the remaining slots are dropped; the copy
in production stays and waits for a slot. `[General] UpgradeQueueLimit=yes` turns the
limit on; without it, as on the Classic and CnCNet rules, upgrades can be built ahead
of their host.
