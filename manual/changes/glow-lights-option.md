---
title: Light lamps, fires and Tiberium like the spotlight, with a Glow lights row
category: feature
release: 26.11.4
targets:
- type: key
  id: LightBlending
  effect: changed
---

In the GPU world view, vehicle headlights and taillights, the light fires and Firestorm walls throw, and Tiberium fields now light the ground and what stands on it the way the light tower's spotlight does: an evenly lit pool with a soft rim that tints the colour underneath instead of washing it out. Each keeps its own colour, size and strength.

The Light blending row on the video options page is now Glow lights, kept in `[Video] LightBlending=`. `Spotlight` (the default) is the new look. `Light map` is the same look at full strength. `Additive` is the classic screen add, with the Tiberium field glow as a haze. `Off` draws none of these lights: no headlights or taillights, no fire or Firestorm glow, no Tiberium or silo glow.
