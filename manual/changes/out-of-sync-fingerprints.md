---
title: Record state fingerprints in the out-of-sync report
category: feature
release: 26.11.5
targets: []
---

Every 32 frames of a network game the engine now notes a fingerprint of the game state: a checksum for each kind of object, each house's credits, power, drain, kills and losses, the random generator position and the mode clock. The last 64 fingerprints are written to the end of the out-of-sync report. They are not compared between players while the game runs and do not change what the game computes. `tools/syncdiff/syncdiff.py` reads two or more reports and names the first frame, object kind and house that differ.

The fingerprint also records the credit value of all ore on the map and the summed health of units, infantry, buildings and aircraft. The checksum the players compare each frame is unchanged; these figures stay in the report until soak runs show they never differ on healthy matches.
