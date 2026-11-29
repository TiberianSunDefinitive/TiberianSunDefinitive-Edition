---
title: Incremental sight scans the whole radius
category: fix
release: 26.11.1
targets: []
---

A unit's sight, when it moves one step, no longer skips the inner cells of a sight range above 2 when `RevealByHeight` is off. The full radius is scanned, so a cell that was missed earlier is revealed.
