---
title: Veins grow over slopes and grow back there after harvesting
category: feature
release: 26.12.14
targets:
- type: key
  id: VeinsGrowOnSlopes
  effect: added
- type: system
  id: veins
  effect: changed
---

Under the Definitive rules veins on sloped ground follow the rules of flat ground. A straight ramp that turns mature now draws its neighbours into the field at once, a slope a weed eater harvests keeps a thin vein piece beside mature veins and grows back instead of going bare for good, and mature veins on a slope attack what stands in them. Fields no longer leave bare bands along slopes or small loose patches cut off from the field after harvesting. `[General] VeinsGrowOnSlopes` switches it; its code default is the original game's rule, which the Classic and CnCNet rules keep. This changes how veins grow in every match played under the Definitive rules.
