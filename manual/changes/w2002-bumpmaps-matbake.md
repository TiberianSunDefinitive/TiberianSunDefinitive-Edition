---
title: Missing/mismatched MATP bakes, -DATADIR fallback, radar dish normals, and MAT_OBJECT emissives
category: fix
release: 26.12.8
targets:
  - type: system
    id: gpu-world-view
    effect: changed
---

Completes `.MATP` material map coverage and fixes sprite material shading in the GPU world view:

- **Updated `LOOSE.MATP` and `STRUCTX.MATP` bakes**: adds missing and dimension-corrected material maps across `127` loose entries (including `WEEDGUY.SHP`, Nod sensor arrays, Tiberium trees, and `DROPPOD`/`DROPPOD2`) and `67` structure extras (including `GTAIRS*`, `GTDROP*`, buildups, and turret/active animations), with lamp emissives raised on unbaked lit structure pixels.
- **`-DATADIR\MatMaps` lookup fallback**: `Ensure_Indexed` (`gpumaterial.cpp`) falls back to `<DataDirectory>\MatMaps\` (`Data_Directory_Name()`) when the working directory's `MatMaps\` yields no packs, keeping material maps active when launching isolated or `-DATADIR` builds.
- **Radar dish normals and `MAT_OBJECT` emissives**: `fs_gpusprite.sc` preserves `MAT_STRUCTURE` material-buffer writes and sun shading on `GPU_FX_FRAME_BLEND` blended animations (such as rotating radar dishes) while excluding `MAT_OBJECT` and decal passes from frame-blended artifacts, and extends dark-scene emissive glow to `MAT_OBJECT` sprites carrying baked emissives.
