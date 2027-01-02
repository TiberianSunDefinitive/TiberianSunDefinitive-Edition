---
title: Carryalls pick up and drop off water-capable vehicles over open water
category: fix
release: 26.12.22
targets:
- type: system
  id: aircraft-operations
  effect: changed
---

Under the Definitive rules, a Carryall ordered to pick up a friendly vehicle on open water (`APC`, `HVR`, `LIMPET`,
and non-habitat-locked `SPEED_FLOAT` / naval craft) now descends cleanly instead of snatching the unit from cruise
altitude and auto-dumping it ashore after 12 seconds.

- **Pickup & descent height:** Empty Carryalls in active pickup contact descend over open water to a hover-safe
  altitude (`target AGL + 80`, capped strictly below `FlightLevel`) so hovering vehicles such as `HVR` and `LIMPET`
  are lifted without model clipping. Pickup also verifies the Carryall has descended near pickup height, tracks a
  tethered unit that finishes stepping one cell after `RADIO_HOLD_STILL`, and checks the contacted unit's own
  `IsOnBridge` state.
- **Drop-off & self-deploy legality:** Carryall landing-zone validation and self-deploy (`Can_Deploy_Now`) now use
  the carried vehicle's own `Speed` and `MZone` (plus naval water-only rules). Amphibious, hover, and naval units
  can be set down directly on open water; land-only vehicles redirect to the nearest legal shore cell and show
  `ACTION_NO_DEPLOY` over open water; water-only naval units reject land and bridge decks.
- **Post-pickup idle & empty safety:** After latching a vehicle over open water with no queued route, the Carryall
  clears `WaterHoverTicks`, climbs straight up to cruise altitude (`FlightLevel`), and holds hover on guard
  indefinitely until ordered elsewhere. Empty Carryalls ordered onto open water with no pickup target still refuse
  to land (`26.12.3` water hover preserved).
- **Cursor & radio parity:** `What_Action` and `RADIO_WANT_RIDE` share the same legality check, rejecting
  habitat-locked wildlife, sinking or falling units, tunnels, weapons factories, and units swimming under bridges
  while keeping pickups on bridge decks allowed.
- **Water presentation:** Descending Carryalls emit water spray/ripple downwash instead of the dry `CARYLAND` dust
  ring over open water, and carried amphibious vehicles no longer draw their waterline (`W`) hull in mid-air.
