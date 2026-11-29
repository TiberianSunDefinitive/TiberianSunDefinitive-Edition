---
title: Smudge placement tests every covered cell against the map edge
category: fix
release: 26.11.1
targets: []
---

A multi-cell smudge such as a large crater is refused when any cell it would cover lies outside the map bounds. Before, only the cell it was placed at was tested.
