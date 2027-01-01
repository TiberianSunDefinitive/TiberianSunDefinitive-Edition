---
title: Every faction has its own Construction Yard
category: feature
release: 26.12.21
targets:
- type: system
  id: rendering
  effect: changed
---

GDI's Construction Yard carries the eagle, Nod's the hexagon, and a yard that belongs to neither has a bare wall. Both sides shared one model with GDI's eagle before. The engine takes the model from the section of `buildings.ini` that carries the name of the original house or side after two underscores, such as `[GACNST__NOD]`, and the plain section where there is none. That holds for every structure, so a new faction needs its files and a section, no change to the engine. A captured yard keeps its original emblem. A Nod MCV uses the Nod model even when a mission calls the vehicle `MCV`.
