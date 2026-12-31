---
title: Gas vents keep their map's settings in a loaded game
category: fix
release: 26.12.20
targets: []
---

After a saved game was loaded, gas vents on a map with its own `[GasVents]` section went by the theater's values. They keep the map's own. Saves carry them from save format `0x000279`; for an older save they are read from the map's file, if it is still there. This changes the simulation after such a load.
