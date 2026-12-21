---
title: Add global and per-type MaxPips row limits
category: feature
release: 26.12.18
targets:
- type: key
  id: MaxPips
  effect: added
- type: key
  id: MaxPips
  scope: global-rules
  effect: added
- type: key
  id: MaxPips
  scope: aircrafttype
  effect: added
---

Adds `[AudioVisual] MaxPips=` (default `5,5,5,10,8` for Ammo, Tiberium, Passengers, Power and Charge) and per-type `MaxPips=` overrides while keeping omitted building Tiberium and Power rows width-capped and leaving gameplay capacities unchanged.
