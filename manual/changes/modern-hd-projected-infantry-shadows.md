---
title: Re-project Modern HD ground infantry shadows along the scene sun direction
category: feature
release: 26.12.11
targets:
  - type: system
    id: gpu-world-view
    effect: changed
---

Under Modern HD rendering, ground infantry shadows are re-projected on the GPU from the live body sprite silhouette along the sun-cast ground direction (`+0.9597, -0.2809`), anchored at the unit's feet (`LowestRow`) instead of using the legacy baked SHP shadow frame (`projshadowmath.h`, `gpusprite.cpp`, `fs_gpusprite.sc`, `techno.cpp`, `drawcull.h`).

- **Consistent shadow alignment**: brings ground infantry shadows into alignment with Modern HD building, vehicle, and prop shadows without altering simulation state or Classic rendering.
- **Terrain and bridge handling**: adds uphill ramp depth headroom on `E`/`NE`/`N` slopes and elevated bridge-deck culling headroom so projected shadows remain intact on ramps and high bridges while preserving silhouette clipping and stealth behavior.
