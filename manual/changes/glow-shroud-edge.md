---
title: Reveal glows at the same edge as the shroud
category: fix
release: 0.2.38
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Tiberium glow, transient flashes (muzzle, explosion, laser ends, Firestorm and
laser fence glow) and the combat effect lights now use the same height-aware
shroud rule the soft shroud draws by. A glow no longer shows from a shrouded
cell, and it no longer disappears from visible raised ground, so glows appear
and vanish at the same edge as the ground and objects under them.
