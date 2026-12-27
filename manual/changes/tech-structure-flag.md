---
title: Yellow wrench flag for functional tech structures
category: feature
release: 26.12.20
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

Every functional tech structure now flies a waving flag with a diagonal wrench and hazard border in both standard (`1x` SHP) and HD (`4x` TC32) artwork modes.

- **Default and house colors**: Neutral and passive tech structures fly the flag in yellow (`DarkGold`, with fallbacks `DarkYellow`, `Gold`, and `Yellow`) with black markings. Captured structures recolor the cloth to the owning house's scheme and switch to white markings (`TECHFLGW`) on dark house colors.
- **Full coverage**: Remappable tech structures (`TSPIKE`, `CAOLDWF`) and the Civilian Armory (`CAARMR`) now fly the flag as well. On `CAARMR`, the flag mounts onto the courtyard flagpole and replaces the small grey `CAARMR_A` overlay. Garrisoned civilian buildings continue to use `GARFLAG.SHP`.
- **Animation and damage**: A 20-frame looping cloth animation waves continuously with wind speed, freezes while paused, casts a matching ground shadow, and switches to a tattered state when the structure falls to yellow health or below.
