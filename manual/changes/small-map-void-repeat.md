---
title: Keep the empty space around a small map black
category: fix
release: 0.2.0
targets: []
---

Playable cells are drawn even when shrouded, so SHROUD.SHP can fade them. A
shroud frame is clipped to the view, not to a single cell box, so neighboring
frames can overlap. Unmapped cells still draw their ground diamond and the extra artwork that
fills height faces. Cells outside the local map
stay undrawn, and neighbors past that edge count as shrouded when a shroud
frame is chosen. Out-of-view depth and alpha writes stay on a discard word;
a discard address is not folded back into the ring. A full colour rebuild
also clears depth and alpha and rewinds their pan origin so those buffers
stay aligned with the colour cache. A map that cannot fill an axis is
rebuilt instead of panning the tile cache, including on the first frame.
