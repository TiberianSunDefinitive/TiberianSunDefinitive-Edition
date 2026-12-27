---
title: Land beyond the edge of the playable area
category: feature
release: 26.12.20
targets:
- type: key
  id: EdgeScenery
  effect: added
- type: system
  id: gpu-world-view
  effect: changed
- type: system
  id: map-generation
  effect: changed
- type: format
  id: save-games
  effect: changed
---

A map with `[Map] EdgeScenery=yes` has no black border in the GPU world view. The view runs some cells past the playable area over the real land of the map, in full color. Where a view larger than the map would show its end, the land fades into mist. Nothing out there can be entered, built on or clicked; the map loads, plays and scores as before. Where a mission enlarges its playable area later, an edge that still has to move keeps the black border until then.

Random maps of the Pacific Northwest have such land: mountain ranges, single giants, forest and open sea stand round the playable area. The other environments and every map without the key keep the black border, pixel for pixel.

The Land beyond the edge row on the video options page, kept in `[Video] EdgeScenery=`, brings the black border back. Saves record the key; older saves load with the black border.
