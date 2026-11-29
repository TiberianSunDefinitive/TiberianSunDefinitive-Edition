---
title: Nod war factory roof vents glow on the roof only
category: fix
release: 26.11.27
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view, the Nod War Factory roof vent lamps (`NAWEAP` and `NTWEAP`) no longer project onto the ground beside the door and pad where the building body clipped them, and their lamp weight matches the other structure lamps.
