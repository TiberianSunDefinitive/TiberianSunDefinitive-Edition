---
title: The Elite star has smooth edges
category: fix
release: 26.12.13
targets:
- type: system
  id: veterancy
  effect: changed
---

With HD unit indicators on, the gold Elite star and its dark border were filled as solid shapes, so
their outlines stepped from pixel to pixel. The star keeps its shape, size, colours, outline and
place, and its edges now fade over one pixel at every display scale, as the Veteran chevron's do.
