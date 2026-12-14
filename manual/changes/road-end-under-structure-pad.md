---
title: A road's end no longer shows through the pad of a structure built on it
category: fix
release: 26.12.14
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view, a structure with a pad (a Tiberium Refinery, a War Factory and the like) built over the end of a paved
road showed two dark road-coloured wedges in its pad, as in the player's base of the first GDI mission. They were the rounded
end of the road, which the tile art places a few rows above the ground. The road's end now lies on the ground: where nothing
stands on it, it looks as before, and under a pad the pad is drawn whole. Only what is drawn changes.
