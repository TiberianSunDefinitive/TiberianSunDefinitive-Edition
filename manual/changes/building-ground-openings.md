---
title: Underground stairs and tunnel ramps of buildings stay visible
category: feature
release: 26.12.21
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Parts of a 3D building that go below ground level — the sunken stairs in front of the Hand of Nod and the ramp leading down into a Nod tunnel entrance — used to be buried behind the ground picture. They now remain visible as 3D models by day, at night and in snow, while higher ground standing in front of the building still hides them. Model makers can enable this cut-in for a structure by adding `Dug=yes` to its section in `HD\Buildings\buildings.ini`. In the Classic 1999 view the original building pictures are drawn as before.
