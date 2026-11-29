---
title: Harvest the field edge nearest the refinery
category: feature
release: 0.2.0
targets:
- type: system
  id: tiberium
  effect: changed
---

A harvester looking for Tiberium now takes a cell on the rim of the field
closest to its nearest dock, not a random or merely nearest-ring patch.
Occupied rim cells are skipped so a second harvester works the next cell
along that same home-facing edge.
