---
title: Vehicles keep their distance behind a slower one
category: balance
release: 26.12.20
targets:
- type: key
  id: VehiclesKeepDistance
  effect: added
- type: system
  id: movement-and-terrain
  effect: changed
---

Under the Definitive rules, a vehicle, mech or hovercraft behind a slower friend that goes the same way takes on its speed and stays about a cell behind it. Before, it ran up to the one ahead at full speed and stopped in every cell. A faster vehicle drives round where there is a free cell beside it. `VehiclesKeepDistance=no` in `[General]` restores that. This changes the simulation under the Definitive rules.
