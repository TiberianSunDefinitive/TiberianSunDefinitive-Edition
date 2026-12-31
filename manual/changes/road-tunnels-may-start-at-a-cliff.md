---
title: Let the roads of tunnels on random maps begin at their cliff
category: fix
release: 26.12.21
targets:
- type: system
  id: map-generation
  effect: changed
---

Where a new road meets a cliff, the generator keeps the row of cells in front of the rock free. The road to a tunnel has to cross just that row, so no random map had a road tunnel any more. Roads that lead to a mouth may cross it again; all others keep off it.
