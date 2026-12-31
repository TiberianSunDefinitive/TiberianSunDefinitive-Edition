---
title: Retire the Classic 1999 visual mode and lock HD and 3D artwork on
category: feature
release: 26.12.20
targets:
- type: command
  id: VisualMode
  effect: removed
- type: key
  id: HdArtwork
  effect: deprecated
- type: key
  id: Building3D
  effect: deprecated
- type: key
  id: Vehicle3D
  effect: deprecated
- type: system
  id: rendering
  effect: changed
- type: system
  id: v2-shell
  effect: changed
- type: format
  id: keyboard-ini
  effect: changed
---

The Classic 1999 visual mode and its `VisualMode` (`F11`) command are retired; the Modern HD GPU world view is always active.

HD artwork, 3D structures, and 3D vehicles are permanently enabled. The "HD artwork" and "3D buildings" rows are removed from the Video options page, while "Fortified buildings" (`GarrisonArt`) and "Full detail when zoomed" (`ZoomDetail`) remain independent toggles. Legacy `[Video]` `HdArtwork`, `Building3D`, and `Vehicle3D` entries in `SUN.INI` are ignored and are no longer written when saving settings. Simulation rules, saves, and multiplayer sync are unchanged.
