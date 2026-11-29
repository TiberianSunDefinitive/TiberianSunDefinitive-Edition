---
title: Pavement goes under walls
category: fix
release: 0.2.38
targets:
- type: system
  id: walls-and-gates
  effect: changed
---

Painting or placing pavement now lays it under the house's own walls as it already does under its
buildings. The cell is paved as it lies, never levelled, and the wall stays standing on it. Walls of
another house, and every other overlay, still keep their cell clear of pavement.
