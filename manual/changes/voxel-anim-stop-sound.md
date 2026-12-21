---
title: Play StopSound when a voxel animation is removed
category: feature
release: 26.12.18
targets:
- type: key
  id: StopSound
  scope: voxelanimtype
  effect: added
---

Adds `StopSound=` on voxel animation types to play a registered sound once at the animation's center on normal expiry or explicit removal. Scenario teardown, save loading and failed creation stay silent, and omitting the key keeps voxel animation removal silent.
