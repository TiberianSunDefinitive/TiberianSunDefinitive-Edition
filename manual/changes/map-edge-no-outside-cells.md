---
title: The map ends on a straight line with nothing drawn past it
category: fix
release: 26.11.25
targets:
- type: system
  id: map-visibility
  effect: changed
---

Cells outside the playable map are no longer drawn, so no tile tips show along the map edge. The map ends on a straight line half a cell inside the outer tips of its outermost cells, where whole playable cells fill the line, and everything the world view draws past it (ground, shadows, overlays, ion storm arcs, weather, light) is black. Units, infantry and aircraft are not cut at the line. Scrolling limits, shroud, radar and the minimap are unchanged.
