---
title: Collapsing structures keep all their parts and leave lasting smoke
category: fix
release: 26.12.2
targets:
- type: key
  id: BuildingCollapse
  effect: changed
---

A structure collapsing in the GPU world view now sinks with every part it was drawn with, each at its own place: a radar's dish,
lights, power plant turbines and other upgrades, a component tower's weapon, a war factory's front and, if a vehicle was leaving,
its door, and the voxel turret of a deployed Tick Tank or artillery. Before, the animations were drawn at the middle of the
structure and the front, door and turret vanished at once. Parts that rise above the body go out of sight with it.

The dust round the footprint and off the falling top is thicker, wider and darker and lasts about seven seconds, and smoke now
rises from the wreck for about fourteen seconds after the blasts, drifting with the wind. Only what is drawn changes.
