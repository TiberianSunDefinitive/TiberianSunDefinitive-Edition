---
title: Refuse a scenario whose terrain data is damaged
category: fix
release: 0.2.41
targets:
- type: format
  id: scenario-terrain
  effect: changed
credit:
- gunnarbeutner
---

A scenario whose `[IsoMapPack4]` or `[IsoMapPack5]` section does not decompress, expands to a length other than its block headers claim, or stops mid-record now stops loading and reports damaged map data, naming the section in the debug log. A clean end between two cell records without a trailing `CELL_NONE` is accepted so custom maps from editors that omit the terminator load. Before, a damaged pack kept the cells read up to that point and started with the rest of the map missing.
