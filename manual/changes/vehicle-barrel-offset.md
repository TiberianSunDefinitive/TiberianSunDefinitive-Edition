---
title: Place a borrowed ground-level barrel on a vehicle's turret
category: fix
release: 0.2.33
targets:
- type: key
  id: BarrelOffset
  effect: added
- type: format
  id: save-games
  effect: changed
---

`BarrelOffset=` in a vehicle's art section moves the root of its voxel barrel to that point in the turret's frame, in leptons forward, side and up, and the barrel pitches about that root. It is for barrel art modelled at the ground origin, as a deployed form's barrel is. The default, 0,0,0, keeps the old placement, where the barrel stays at its file position and pitches about the fire point. Drawing only. Saves carry the key.

On the Definitive rules the Tick Tank's mobile barrel now meets its turret, at the point where the deployed Tick Tank holds it.
