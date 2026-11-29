---
title: Map previews are the in-game picture scaled down
category: feature
release: 0.2.38
targets:
- type: system
  id: map-visibility
  effect: changed
---

The skirmish and multiplayer map lists, the random map generator and the
loading screen now show the map drawn the way the in-game view draws it:
terrain, cliffs, water, Tiberium, overlays, terrain objects and the structures
placed in the map file, without shroud or units. The picture covers the map's
`LocalSize` area, keeps its proportions and is averaged down in linear light.
Start positions are marked on top as before. Pictures are cached in
`Cache\Previews`; every map is rendered once, the first time the skirmish setup
opens after the update.
