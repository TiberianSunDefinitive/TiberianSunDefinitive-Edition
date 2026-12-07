---
title: Compact v2 HUD superweapon and power gauges, universal cloud feathering, and Mutated Red-Zone lighting
category: feature
release: 26.12.10
targets:
  - type: system
    id: v2-hud
    effect: changed
  - type: system
    id: sidebar
    effect: changed
  - type: system
    id: superweapons
    effect: changed
  - type: system
    id: power
    effect: changed
  - type: system
    id: gpu-world-view
    effect: changed
  - type: system
    id: crates
    effect: changed
---

Refines the v2 in-game HUD, flat world indicators, cloud shadow softening, crate shader FX, and Firestorm Mutated environment grading (`hud.cpp`, `unitind.cpp`, `unitindlogic.h`, `bgfxbackend.cpp`, `ion.cpp`, `atmosphere.h`, `fs_worldfx_scene.sc`, `fs_worldlight.sc`, `crate.cpp`):

- **Compact superweapons, power load gauge, and command bar**: superweapon tiles use a `128 × 120 u` layout (`Update_Super`) with a dedicated `20 u` header (`MM:SS` and slot/hotkey off the cameo art, centered `READY` / `LOW POWER` / `ION STORM` / `NO FUNDS` / `|| ON HOLD`), unobstructed `128 × 96 u` cameo, and `4 u` linear charge foot. `Paint_Power` pairs the `CR` silage bar with an 11-segment dashed load/capacity bar under `PWR` (`232/168` split), while the command bar groups controls behind `2 u` rules with a `96 × 72 u` primary cameo well, joined 4-cell stance bar, right-anchored control groups `1–9`, blank empty build-grid cells, single-line radar offline cause pill, and flat `SHELL_*` health bars with a `220/480 ms` white damage ghost.
- **Universal Gaussian cloud feathering and Firestorm Mutated Red-Zone grade**: fair-weather (`_CloudFairTexture`, 6-pass) and storm (`_CloudTexture`, 8-pass) cloud masks apply separable 9-tap Gaussian smoothing across all environments and scenarios. Genuine Firestorm Mutated scenarios (`ENV_MUTATED`) apply warm rust-amber Red-Zone sunlight grading and S-curve contrast while protecting green/blue Tiberium and orange vein hues.
- **Night lamp ground tinting and crate lifecycle FX**: powered `GALITE` posts cast wider feathered multiplicative ground tint pools at night without washing out bright snow or terrain highlights, and crate spawn, pickup, and expiry events emit coordinated GPU and sprite ring/flash FX.
