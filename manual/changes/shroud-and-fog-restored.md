---
title: Keep shroud and fog logic without stamping the tactical view
category: fix
release: 0.2.0
targets:
- type: system
  id: map-visibility
  effect: changed
---

Play does not hide the tactical view, the radar, or orders behind shroud or
fog. Every scenario opens mapped, fog of war is forced off, and
`Is_Shrouded` and `Is_Fogged` answer false. Reshroud and cover regrowth do
not put cover back. `SHROUD.SHP` and `FOG.SHP` are not written into the
tactical alpha buffer. Cloak drawing and targeting are owned by
[Cloaking and detection](/systems/cloaking/).
