---
title: Draw plants and other terrain objects from 3D models
category: feature
release: 26.12.21
targets:
- type: key
  id: HdArtwork
  scope: client-settings
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
---

A plant, a rock or any other terrain object can have a 3D model of its own in every theater, where only some Badlands trees had one. The trees of the temperate, snow, Pacific Northwest and Tokyo theaters and the alien plants have theirs now, with simpler models for the far view. The model stays when the object is damaged, burns, is driven over or moves by its rules, and it takes snow and rain. Models are read with the map, so none appears late while you scroll. Objects without a model keep their pictures.
