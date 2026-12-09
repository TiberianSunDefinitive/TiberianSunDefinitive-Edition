---
title: Deprecate volumetric god rays
category: fix
release: 26.12.12
targets:
- type: key
  id: GodRays
  effect: removed
---

Volumetric god rays have been deprecated and removed from the GPU world-lighting pass and from **Options → Video → World and Effects**. Existing `[Video] GodRays` entries in `sun.ini` are harmlessly ignored and are no longer written when saving settings.
