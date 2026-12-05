---
title: End a scripted attack whose target is already destroyed
category: fix
release: 26.12.0
targets: []
---

A team script step that attacks the object on a waypoint now ends at once when that object was
destroyed before the step began, instead of shelling the empty ground for ever. In Nod's
"Destroy the Mammoth Mk II Prototype" the Mammoth's chin gun destroyed some of the parked test
vehicles out of order, so the weapons test stopped and the mission never went on. Bridges, walls,
blastable cliffs and attacks by aircraft keep their target as before.
