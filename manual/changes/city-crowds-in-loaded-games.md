---
title: City crowds and traffic keep to their streets in a loaded game
category: fix
release: 26.12.20
targets: []
---

When a saved game with city crowds was loaded, the pavements and roads that pedestrians and traffic keep to were worked out before the map's buildings were back. Pavement under a building counted as free, and the people who came out of a building no longer matched its district. Both are now worked out once the whole map is back, also for games saved by earlier versions. This changes the simulation after such a load.
