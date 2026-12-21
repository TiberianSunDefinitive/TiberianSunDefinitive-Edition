---
title: Wheeled vehicles cut corners on an arc and no longer spin on the spot; the Attack Cycle drives as a motorcycle
category: feature
release: 26.12.18
targets:
- type: key
  id: Locomotor
  effect: changed
- type: key
  id: SmoothTurning
  effect: changed
- type: system
  id: movement-and-terrain
  effect: changed
---

Under the Definitive ruleset, `Wheeled` vehicles drive one arc across each corner of their route instead of passing through every cell centre, so 90° corners are driven nearly twice as wide (radius about 160 leptons instead of 88) and never slower. A turretless vehicle aiming its gun, or any other turn asked of a stationary vehicle, pivots about its front wheels in the stock `ROT` time instead of spinning on the spot, and a vehicle with a fixed gun that plans its stop from the start of its last step arrives turned toward its target. A move that starts behind a car and then bends away backs into its first cell and drives on, and a route straight back behind a vehicle starts as a forward U-turn through a free cell beside it, instead of a three-point turn on the spot. The Attack Cycle (`BIKE`) now uses the new `Motorcycle` locomotor (`{4A58274C-9839-11D1-B709-00A024DDAFD1}`): it never backs up and pivots about its front wheel. With Smooth turning on, motorcycles lean into turns and cars roll slightly outward.