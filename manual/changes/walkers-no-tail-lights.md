---
title: Walkers never show tail lights
category: fix
release: 26.12.0
targets: []
---

Tail lights are now ruled out for every walker, sprite-drawn unit and unit marked `NonVehicle=`, whatever lamp entry it resolves to, and a unit type's lamp entry is checked by name, so a Cyborg Reaper can no longer pick up another vehicle's tail lights after a second match in one session.
