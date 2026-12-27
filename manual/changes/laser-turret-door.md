---
title: In the HD artwork the Nod Laser Turret's gun rides its lift and the door closes over it
category: feature
release: 26.12.20
targets:
- type: key
  id: HdArtwork
  effect: changed
- type: system
  id: rendering
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
---

While the option "HD artwork" is on, the gun of a Nod Laser Turret is a picture that rides the lift: it turns to one side, draws in its barrel, folds and goes down with the pylon, and the door closes over it. An enemy you can see near it, a target or damage opens the door and raises it again, and it rises the same way when it is built. Lowering takes 3 game seconds and rising 1.75, or 0.4 with a target. A turret sold while it is shut stays shut, and a turret short of power, which can still fire, lowers and rises like any other. Its beam starts at the lens inside the barrel, and the gun is drawn on the line to its target and stays on it while the beam burns.

This takes the Modern HD visual mode and the complete set of pictures: `NTLASRUP`, its snow version `NALASRUP` and `LASERGUN`, each a `.SHP` file with its `.TC32` twin, and the `.TC32` twins of `NTLASR` and `NALASR`. If a file is missing or does not fit, or with the option off, the turret is drawn whole in its original art: the voxel gun retracts into the pylon, which goes down to the open pit.

Only what is drawn changes. A shot is never held back, and saves, replays and multiplayer checksums are unchanged.
