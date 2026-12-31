---
title: Vehicles back up and back out instead of turning on the spot
category: balance
release: 26.12.20
targets:
- type: key
  id: VehiclesBackOut
  effect: added
- type: system
  id: movement-and-terrain
  effect: changed
---

Under the Definitive rules, a vehicle on tracks or wheels whose route begins behind it backs up when the whole way is no longer than three cells. Boxed in on a longer way, it backs out along its route, swings its tail into the first free cell beside it and drives off forwards from there. It turns on the spot only when neither works and there is no room to come round. `VehiclesBackOut=no` in `[General]` restores the turn on the spot. This changes the simulation under the Definitive rules.
