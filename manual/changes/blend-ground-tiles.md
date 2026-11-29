---
title: Blend ground tiles instead of ending patches in diamonds
category: feature
release: 26.11.5
targets:
- type: key
  id: BlendGround
  effect: added
---

In the GPU world view's true-colour look, sand, rough ground, grass, snow-theatre rock and the Firestorm crystal and blue mold ground fade into the ground beside them with an irregular, noise-shaped border one cell wide, instead of ending in the diamond outline of their transition tiles. Two ground types that touch directly (sand against rough ground, say) blend with each other. Grass blades, relief and the Firestorm glows follow the blend. Borders stay crisp where the ground meets a cliff, a step of two or more levels, a ramp, water, a shore, a road or pavement, and a transition tile next to one of those keeps its painted fade.

The Blend ground tiles row on the video options page, kept in `[Video] BlendGround=` (default `yes`), turns it off. It changes only what is drawn: maps, saves and the simulation are untouched. The classic view and compare frames never blend.
