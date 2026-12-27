---
title: Light infantry and engineers can have a GDI and a Nod picture
category: feature
release: 26.12.20
targets:
- type: system
  id: rendering
  effect: changed
---

`E1GDI.SHP`, `E1NOD.SHP`, `ENGINEERGDI.SHP` and `ENGINEERNOD.SHP`, each with an optional `.TC32` of the same name, replace the shared picture for soldiers of that side. Civilian and mutant houses take the GDI picture. A missing file, or one whose canvas or frame count differs from the stock file, leaves the stock picture; a larger sheet with in-between pictures is described in its own entry. A disguised spy takes the picture of the viewer's own side, as it takes the viewer's color.

In the classic visual mode, infantry are always drawn from the 8-bit file. None of it touches the simulation, saves or multiplayer.
