---
title: Add OmniFire and Suicide weapon keys
category: feature
release: 0.2.40
targets:
- type: key
  id: OmniFire
  scope: weapontype
  effect: added
- type: key
  id: Suicide
  scope: weapontype
  effect: added
- type: key
  id: DeleteOnSuicide
  scope: weapontype
  effect: added
---

A weapon can now set `OmniFire=yes` (a vehicle fires without first turning its turret or body to face the target), `Suicide=yes` (the firer is destroyed by the shot) and `DeleteOnSuicide=yes` (the firer is removed without dying). All default to no.
