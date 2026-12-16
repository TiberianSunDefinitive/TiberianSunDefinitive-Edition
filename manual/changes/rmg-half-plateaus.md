---
title: Random maps have half-height plateaus
category: feature
release: 26.12.17
targets:
- type: system
  id: map-generation
  effect: changed
- type: key
  id: HalfCliffSet
  effect: changed
---

The random map generator places free-standing plateaus two levels high, walled with the half cliff set and climbed by two or three ramps on different sides. The cliff setting decides how many: none at 0, and up to sixteen on the largest maps at 100. The accessibility setting makes the third ramp more likely.

A half plateau stands on level open ground with four open cells all round it, and never touches a full cliff, water, a bridge, a road, a building, tiberium, veins or the ground round a start. It is placed after all of those and draws on a random stream of its own, so for the same seed they stay where they were without it; the hills and the ground cover, which come later, go round it. A symmetric map gets the same plateau at each mirrored place. All of this holds for temperate and snow maps and for the World Domination Tour.

A theater file without the half cliff sets gives the maps of before. Cached previews of generated maps are rebuilt once.
