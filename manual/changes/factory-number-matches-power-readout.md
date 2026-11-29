---
title: Factory queue numbers share size and placement with power plant readouts
category: fix
release: 26.11.27
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Selected factory queue numbers now use the same interface-scaled font size and `BuildingClass::Readout_Point` anchor below the near foundation corner as power plant output readouts, without scaling with camera zoom. Construction Yards continue to hide the queue number.
