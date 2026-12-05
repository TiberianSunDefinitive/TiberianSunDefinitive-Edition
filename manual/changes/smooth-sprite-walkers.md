---
title: Sprite walkers step by distance walked
category: feature
release: 26.12.2
targets:
- type: key
  id: SmoothStructureAnims
  effect: changed
---

The Titan, Wolverine, Juggernaut, Cyborg Reaper and Core Defender now take their walk frame from the distance they have moved, as soldiers already do, instead of from a tick counter that ran at the same pace whatever their speed. Their feet no longer skate while they speed up or cross slow ground, and a walker starts its first step from the pose it stood in. A walker sped up by a speed crate, veterancy or a downhill run moves its legs faster rather than lengthening its stride, and does not change the stride of the other walkers of its type. Turning on the spot still steps with the game's counter, and reversing runs the walk backwards by distance. The game's own walk counter, saves and online play are unchanged. `[Video] SmoothStructureAnims=` (the row "Smooth animation", default `yes`) turns it off with the other smoothing; the Classic look ignores it.
