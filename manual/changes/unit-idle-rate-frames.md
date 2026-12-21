---
title: Add IdleRate, StartIdleFrame and IdleFrames for shape vehicles
category: feature
release: 26.12.18
targets:
- type: key
  id: IdleRate
  effect: added
- type: key
  id: StartIdleFrame
  effect: added
- type: key
  id: IdleFrames
  effect: added
---

Techno types accept `IdleRate=` in `RULES.INI` with an `ART.INI` override, and unit image sections accept `StartIdleFrame=` and `IdleFrames=` for stationary SHP animation. Firing, death and voxel rendering keep their existing behavior, and `IdleFrameCounter` remains local presentation state.
