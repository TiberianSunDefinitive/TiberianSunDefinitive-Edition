---
title: A Tokyo random map is not searched for a second time at START
category: fix
release: 26.12.21
targets: []
---

When Lifeforms was switched in the skirmish setup after a random map had been drawn, START no longer trusted
the terrain found for the preview and tried all of them again, up to 16 seconds on a Tokyo map. Tokyo maps
have no lifeforms on them, so START now builds the terrain found for the preview there. A new random map is
also drawn with the choice made in the setup.
