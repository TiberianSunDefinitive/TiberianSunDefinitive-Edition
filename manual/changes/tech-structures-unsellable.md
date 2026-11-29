---
title: Tech structures can be repaired but never sold
category: feature
release: 0.2.0
targets:
- type: system
  id: capture
  effect: changed
---

A BuildingType with `TechBuilding=yes` is a tech structure. Its owner can repair it, but no sale
goes through: the sell cursor shows "cannot sell" over it, the Sell command skips it, a sell order
does nothing when it executes, and neither the computer nor a trigger sells it, including the
computer's sale of a structure it has just captured. The code default is `no`. The Definitive rules
flag the Tech Mech Bays, the Mutant Hovel, the Civilian Hospital, the Civilian Armory and the
Civilian Array, and the Megawealth and Orbital Drop overlays flag the Tiberium Spike.
`Unsellable=` is unchanged.
