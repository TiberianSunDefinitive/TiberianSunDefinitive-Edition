---
title: Build cohesive vehicular road networks on random maps
category: feature
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
---

Random maps under Definitive rules now link towns, compact hamlets, bridges, coast ways, and two to four symmetric map-edge highway portals into a cohesive vehicular road network. A graph planner scales link reach and road length by map diagonal, builds a minimum spanning tree across reachable anchor components using wide two-lane trunks for major anchors and narrow single-lane roads for hamlets, and adds one or two non-parallel chordal loop roads where the tree detour ratio reaches 2.2 or higher while preserving Rot180 and FourWay map symmetry.

Modern roads and compact crossroads or T-junction hamlets (three to six buildings) now activate whenever a theater provides road sets 103 through 105, including Winter maps when snow road sets are present, and fall back to legacy dirt roads when those sets are absent. Vehicular road pathfinding can bridge narrow rivers two to eight water cells wide between flat banks with linked bridge repair huts, keeping at least twelve cells from existing bridges.

Road tunnel mouths laid after the road network stitch within twenty cells into the nearest vehicular road, legacy dirt roads stamp `DRSLPE` slope pieces across standard one-level cardinal ramps, vehicular links no longer terminate in open-ground stubs, and a final pass stitches nearby vehicular dead ends or prunes unstitchable open-field stubs back to their last junction while leaving footpaths untouched. World Domination Tour and non-Definitive seeds remain unchanged.
