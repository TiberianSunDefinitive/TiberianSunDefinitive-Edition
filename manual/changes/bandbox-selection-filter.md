---
title: Add FilterFromBandBoxSelection and FilterBandBoxSelection
category: feature
release: 26.12.18
targets:
- type: key
  id: FilterFromBandBoxSelection
  effect: changed
- type: key
  id: FilterBandBoxSelection
  effect: changed
- type: command
  id: fixed:alt-bandbox-filter-bypass
  effect: added
---

Techno types accept `FilterFromBandBoxSelection=` (default `no`) and `[Options]` accepts `FilterBandBoxSelection=` (default `yes`). Drag-box selections exclude flagged types when mixed with unflagged objects (unless `Alt` is held), allow flagged additions only when the existing player selection holds one, ignore filtered-out objects for `BoxSelectSkipsHarvesters`, play acknowledgment voice only for the first newly selected passing object, restore `AllowVoice` on every exit, and leave `SelectView` unchanged.
