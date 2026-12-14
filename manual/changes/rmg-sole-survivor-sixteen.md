---
title: Generated Sole Survivor maps take up to sixteen players
category: fix
release: 26.12.14
targets:
- type: system
  id: map-generation
  effect: changed
---

In Sole Survivor the map generator's Players setting goes up to sixteen
again, and a generated map is built and played for that many. Sole Survivor
starts every player on open ground, not at a map's start positions, so a map
set for more than eight players is built like the eight-player map of the same
seed and size, and the mode spreads all players over it. Other modes still stop
at eight. A generated map file set for more than eight players builds
correctly in every mode: every machine in a match makes the same map from it.
