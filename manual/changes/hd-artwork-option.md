---
title: One option switches between the original sprites and the HD artwork
category: feature
release: 26.12.20
targets:
- type: key
  id: HdArtwork
  effect: added
- type: system
  id: rendering
  effect: changed
---

The options row "HD artwork", kept in `[Video] HdArtwork=` (default `yes`), decides whether terrain, structures, vehicles, animals and soldiers are drawn from their HD artwork where they have any, or from the original art. "Fortified buildings" and "Full detail when zoomed" stand below it and only count while it is on. It can be changed in a running game.

A civilian structure whose garrison drawing holds an intact and a damaged picture without fortifications (frames 11 and 12) is drawn from them while nobody holds it.

In the GPU world view's Modern HD look the option covers terrain tiles (`HD\Terrain\TEM\`, `HD\Terrain\SNO\` and `HD\Terrain\PNW\`, a folder for each theater), `.TC32` structure and unit sprites (`HD\Sprites\`) and `.VXL` vehicle models (`HD\Voxels\`). A tile keeps its original depth and ground class, and anything without a replacement keeps its original art. The Classic 1999 view (`F11`) shows the original art throughout.

None of it touches the simulation, saves or multiplayer.
