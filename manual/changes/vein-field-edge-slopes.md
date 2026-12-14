---
title: Vein fields thin out at their edge on slopes
category: fix
release: 26.12.14
targets:
- type: system
  id: veins
  effect: changed
---

In the GPU world view, a vein field that ended on sloped ground or beside a cliff ended in hard straight and stepped cuts: the last cells drew the full vein piece right up to the cell's border, because the thin edge pieces a field ends with on flat ground only ever form beside flat cells. A full vein cell that has a side without veins now draws the edge piece that joins only its veined sides, laid onto the slope where it is a slope, so the field thins out there as it does on flat ground. Cells with veins all round look as before, and nothing is drawn where there are no veins. Drawing only; how veins grow is unchanged.
