---
title: Remove the Glow lights row; the spotlight style is the only one
category: feature
release: 26.11.10
targets:
- type: key
  id: LightBlending
  effect: removed
---

The Glow lights row is gone from the video options page. Vehicle lamps, fires, Firestorm walls and Tiberium light the world in the spotlight style, which was the default. The Light map, Additive and Off styles are removed, so the lights are always drawn. `[Video] LightBlending=` is ignored.
