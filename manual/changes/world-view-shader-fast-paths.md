---
title: Specialised world view shaders reduce 4K GPU frame time
category: performance
release: 26.12.3
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The GPU world view now splits heavy terrain, water, weather, Mutated lighting, and point-light
draws into narrower shader variants for cells that do not need expensive branches, and replaces
the terrain tile water-hole check with a per-drawer palette mask test. Mutated lighting
evaluates its field on a quarter-resolution pass before the full-resolution world-show composite.
On 4K scenes, the terrain, lighting, and effect passes produce the same pixels as before while
reducing GPU frame time. Saves, replays, and network matches are unchanged.
