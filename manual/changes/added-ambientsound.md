---
title: Added AmbientSound object type key
category: feature
release: 26.12.18
targets:
- type: key
  id: AmbientSound
  effect: added
---

Adds `AmbientSound=` on `ObjectTypeClass` so modders can attach a following sound effect from `SOUND.INI` to object types using the existing ambient sound table. Existing trigger-attached or restored entries take priority, and omitted values remain silent.
