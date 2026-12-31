---
title: Anti-aliasing, anisotropic filtering, world supersampling, and 3D sharpening options
category: feature
release: 26.12.20
targets:
- type: key
  id: AntiAliasMode
  effect: added
- type: key
  id: AnisoMode
  effect: added
- type: key
  id: WorldSsaaMode
  effect: added
- type: key
  id: Sharpen3D
  effect: added
- type: system
  id: rendering
  effect: changed
---

The GPU world view now exposes four local presentation controls under `[Video]` in `SUN.INI`:

- `AntiAliasMode=` (`Off`, `FXAA`, `SMAA`, default `SMAA`) selects post-process anti-aliasing.
- `AnisoMode=` (`Off`, `16x Soft`, `16x Sharp`, `16x Crisp`, default `16x Crisp`) selects anisotropic texture filtering and mip-bias sharpness on 3D models.
- `WorldSsaaMode=` (`Auto`, `1x`, `2x`, default `Auto`) controls world render-target supersampling.
- `Sharpen3D=` (`0`–`100`, default `0`) sets post-process sharpening strength for 3D models.
