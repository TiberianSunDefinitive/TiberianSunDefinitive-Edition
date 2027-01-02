---
title: Decouple 3D rendering and metadata from base voxels and SHP sprites
category: internal
release: 26.12.22
targets:
- type: system
  id: rendering
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
---

- Decoupled 3D-covered buildings, trees, overlays, infantry, creatures, crowds, and crate signs from requiring base 8-bit `.SHP` files by adding lazy `SHPMETA.INI` metadata lookup (`code/shpmeta.h`) while keeping live `.SHP` files authoritative for custom mods.
- Added 3D Fog of War rendering for remembered buildings (`Building3D::Draw_Fogged`), trees (`TreeMesh::Draw`), and fogged walls, crates, and loose props (`Draw_Overlay_Mesh`).
- Enabled 3D mesh shadow casting on `TreeMesh`, routed burning-tree flames/char/embers through `ShaderFX` instead of `GpuSprite_Set_Flames_Only`, and stopped retaining `ShadowOnly` `.TC32` sheets for shadow-casting 3D trees.
- Added direct name-based `SignSheet` loading and `TcRegistry` standalone `.TC32` header-stub synthesis so 2D `.TC32` overlays and neon signs no longer require a paired `.SHP` carrier.
- Switched `Building3D::Bridge_Ending` to probe `HD/Bridges/*_<THEATER>.TSM` directly without querying legacy theater sprite suffixes, and added graceful `SHPMETA` fallback paths for map previews, radar colors, buildup timing, animation bounds, bird clearance, and wall light occluders.
