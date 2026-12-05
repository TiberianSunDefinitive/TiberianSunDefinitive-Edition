---
title: Tiberium fields glow by density, with pale crystals and rising sparks
category: feature
release: 26.12.3
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view a Tiberium field's glow now follows how dense the field is: it is brightest over a dense middle,
fades smoothly over about three cells past the field with no cell or diamond edges, breathes very slowly and out of step
from one part of the field to another, and is clearly stronger at night than before while staying faint by day. The light the field throws on the ground,
cliffs, units and structures around it is stronger at night and reaches further. Crystals are a paler mint (blue Tiberium a
pale ice blue) with near-white tips at night, and their dark facets keep each crystal's shape. A few bright sparks rise
slowly from grown crystals and glowing plants and go out within two seconds, mostly at night, and the pods and crystals of
Tiberium trees and plants shimmer gently. Everything runs on game time and stays under the shroud with the field.
