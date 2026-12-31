---
title: Factories keep their build speed in a loaded game
category: fix
release: 26.12.20
targets:
- type: key
  id: UnitBuildSpeedMultiplier
  effect: changed
---

After a saved game was loaded, `UnitBuildSpeedMultiplier=` had no effect, and vehicles took a third longer to build with the OLL War Factory. The value is now read from the rules again at every load. This changes the simulation after such a load.
