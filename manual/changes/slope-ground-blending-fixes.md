---
title: Fix ground blending across ramp sets, snow slopes, and shorelines
category: fix
release: 26.12.4
targets:
- type: key
  id: BlendGround
  effect: changed
---

With the GPU world view and `[Video] BlendGround=` enabled, ground blending across slopes now handles all ramp families cleanly and drops the remaining mid-slope seams and cuts:

- Ground blends cleanly across cliff ramps (`SlopeSetPieces`, `SlopeSetPieces2`, `CliffRamps`), Marble Madness slopes (`MMRampBase`), shoreline ramps (`WSLOPE` / `MWSLOP`, keeping water pixels untouched while blending dry bank edges), and generated `LATGEN.INI` slope sets (`SandSlopes`, `GreenSlopes`) and `SandGreen` direct sand-grass transitions without clear fringes.
- Snow theatre slopes (`Rock`, `Grey`, rough, and snow ramps) blend continuously instead of keeping diamond cuts or zeroing diagonal edge masks.
- `CoverMap` slope transitions no longer snap across missing neighbor boundaries, `Lat_Join_Record` / `LatGen_Fixup_Record` keep slope rim consistency and ground brightness accurate, and the shader smooths the mid-slope tiling step while enabling ground detail, scatter, and full tile variation across all slope halves.
