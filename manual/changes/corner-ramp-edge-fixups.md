---
title: Soften the edges of corner ramps against flat ground
category: feature
release: 26.12.2
targets:
- type: key
  id: BlendGround
  effect: changed
---

The original tiles soften the foot and the top of a straight ramp where it meets flat ground, but a ramp that turns a corner keeps its bare slope art and ends in a straight edge. With Blend ground tiles on, the GPU world view now draws a corner ramp (one corner high or three) with the flat ground beside it let in along each level edge that meets flat open ground at the same height, in a ragged band taken from the original straight ramp fix-ups. The ground let in is the neighbour's own (clear, sand, rough ground or grass).

Only the picture changes: the map keeps its tiles, and the classic view and Blend ground tiles off draw as before. The bands are mask pictures (`alphfix<ramp>_<edges>.png`) named in `LATGEN.INI` under `[RampFixups]`; removing the section draws no fix-ups.
