---
title: Deprecate volumetric god rays
category: fix
release: 26.12.12
targets:
- type: key
  id: GodRays
  effect: removed
---

Volumetric god rays are switched off: the GPU world-lighting pass no longer draws them, and the row is gone from **Options → Video → World and Effects**. Existing `[Video] GodRays` entries in `sun.ini` are ignored and are no longer written when saving settings. The god-ray code itself is still in the engine, unused; the benchmark keys `[Benchmark] GodRays` and `GodRaysGain` are read but change nothing.
