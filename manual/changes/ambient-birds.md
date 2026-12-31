---
title: Ambient and reactive birds in the GPU world view
category: feature
release: 26.12.20
targets:
- type: key
  id: Birds
  effect: added
- type: system
  id: gpu-world-view
  effect: changed
---

Maps in the GPU world view now include render-only ambient and reactive birds that flock across the biome and scatter from combat without affecting simulation state. Scenarios can override bird density through `[Weather] Birds=` (`Auto`, `None`, `Sparse`, `Rich`; default `Auto`).
