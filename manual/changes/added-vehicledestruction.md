---
title: Destroyed vehicles heave, shed turrets and scrap, and collapse
category: feature
release: 26.12.4
targets:
- type: key
  id: VehicleDestruction
  effect: added
---

In the GPU world view, destroyed vehicles and walkers no longer vanish in a single frame. Voxel vehicles rock with a blast heave, settle charred and sink into the ground or roll beneath water while launching tumbling detached turrets, gun barrels, and `PIECE`/`TIRE` scrap with bounce sparks and smoke plumes. Sprite walkers such as Titans, Wolverines, Juggernauts, Reapers, and the Core Defender shudder with electrical overload arcs before buckling downward in sheared vertical bands.

`[Video] VehicleDestruction=` in `SUN.INI` (default `yes`) toggles the effect. All visuals run strictly on the render side; unit removal timing, survivor ejection, saves, replays, and multiplayer checksums are unchanged.
