---
title: Let Nod play the dropship mode
category: feature
release: 26.12.17
targets:
- type: key
  id: IsDropship
  effect: changed
- type: command
  id: DropshipBay
  effect: changed
- type: command
  id: SetDropZone
  effect: changed
- type: key
  id: Bay
  scope: orbital-drop
  effect: changed
- type: key
  id: Catalog
  scope: orbital-drop
  effect: changed
- type: key
  id: Dropship
  scope: orbital-drop
  effect: changed
- type: key
  id: FlightBase
  effect: added
- type: key
  id: FlightPerTenCells
  effect: added
- type: key
  id: UnloadFrames
  effect: added
---

The mode that brings armies in by dropship, shown as Reinforcements by its rules, can be played as GDI or Nod. A `Bay`, `Dropship`, `Catalog`, `Tier1A` to `Tier3B`, `Light` and the presets may be given a second time in `[OrbitalDropNod]` for Nod's side; a missing bay or transport falls back to GDI's. `Dropship` may name a tunnelling vehicle. It has no flight, so it keeps a dropship's times: `FlightBase` and `FlightPerTenCells` in `[OrbitalDrop]` say how many frames after the launch the first unit is out, `UnloadFrames` how far apart the units leave, and `SurfaceFrames` how long the vehicle takes from starting up until its first unit is out.

Both sides land by one rule: on ground a tunnelling vehicle can break through if there is any within reach, else on any open ground. Where a tunnelling vehicle cannot come up, its units appear without it. The mode's panel, announcements and emblem follow the player's side; Nod's panel plays `NOD_FLAG.VQA`, silent, in its picture box, and a captured bay of either kind serves its new owner.
