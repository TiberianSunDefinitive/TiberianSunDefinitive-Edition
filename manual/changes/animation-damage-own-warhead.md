---
title: Animation damage uses the animation's own Warhead
category: fix
release: 26.11.1
targets: []
---

An animation that damages what it is attached to over time now uses its own `Warhead=` when it names one. Before, it always used the flame damage warhead. This changes the simulation under the Definitive rules.
