---
title: Add configurable drawing-only electric bolt weapons
category: feature
release: 26.12.18
targets:
- type: key
  id: IsElectricBolt
  effect: added
- type: key
  id: EBoltSegmentCount
  effect: added
- type: key
  id: EBoltLifetime
  effect: added
- type: key
  id: EBoltIterations
  effect: added
- type: key
  id: EBoltDeviation
  effect: added
- type: key
  id: EBoltColor1
  effect: added
- type: key
  id: EBoltColor2
  effect: added
- type: key
  id: EBoltColor3
  effect: added
---

Weapon types accept `IsElectricBolt` and seven tuning keys to draw jagged three-line electric bolts instead of straight weapon lasers on CPU and GPU views. Values clamp to safe limits (`1..64` segments, `0..60` lifetime frames, `1..8` iterations, `0.0..10.0` deviation). Geometry uses presentation randomness only and leaves projectile launch, ammunition, damage, saves, and CRCs untouched.
