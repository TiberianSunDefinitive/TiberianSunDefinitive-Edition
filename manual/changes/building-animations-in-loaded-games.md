---
title: Building animations keep their building in a loaded game
category: fix
release: 26.12.20
targets: []
---

After a saved game was loaded, the animations on a building no longer knew which building they belonged to. Those of a cloaked building stayed in view, and their HD picture, the lamps and the glow of the Firestorm generator were missing until the animation started anew. Loading now gives each animation back to its building, also in games saved by earlier versions. Only what is drawn changes.
