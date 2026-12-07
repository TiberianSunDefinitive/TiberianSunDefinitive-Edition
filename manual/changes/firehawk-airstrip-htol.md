---
title: Add GDI Airstrip and Firehawk HTOL aircraft
category: feature
release: 26.12.4
targets:
- type: system
  id: aircraft-operations
  effect: changed
- type: key
  id: Airstrip
  effect: added
- type: key
  id: HTOL
  effect: added
- type: key
  id: RunwayFacing
  effect: added
- type: key
  id: RunwayThresholdOffset
  effect: added
- type: key
  id: RunwayDockOffset
  effect: added
---

Skirmish and multiplayer matches under the Definitive rules now add the GDI Airstrip (`GAAIRS`) and its Firehawk strike jet (`FIREHAWK`). Unlocked at the GDI Radar (`TechLevel=7`), the Airstrip uses its own slot pool separate from helipads so building one does not grant or consume helipad slots for Orcas or Carryalls. Firehawks perform horizontal takeoff rolls along the runway before climbing out, strafe targets on attack runs, return on a downwind-to-base-to-final glide slope and rollout back onto the runway apron to rearm, and orbit safely in the air instead of landing on open ground when no Airstrip is free. Campaign missions and Classic rules are unchanged.
