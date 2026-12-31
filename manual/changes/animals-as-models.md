---
title: Draw visceroids, Floaters, Fiends and the wild animals from 3D models
category: feature
release: 26.12.21
targets:
- type: system
  id: tiberium-wildlife
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
---

Both visceroids, the Floater, the Fiend and the seven kinds of wild animals are 3D models where `HD\Animals\` holds one. They turn and move smoothly between simulation ticks, go over from one action into the next without a jump, take the light of the hour and of lamps on their real shape and cast a shadow of that shape. Their walk follows the ground they cover. When two small visceroids merge, the large one swells up from their size. Looks, colors and movements are those of the pictures, and an animal without a model keeps its picture. None of this affects simulation state or multiplayer sync.
