---
title: Filter flagged types and transports from drag-box selection
category: feature
release: 26.12.18
targets:
- type: key
  id: FilterFromBandBoxSelection
  effect: added
- type: key
  id: FilterBandBoxSelection
  effect: added
- type: key
  id: BoxSelectSkipsHarvesters
  effect: changed
- type: format
  id: save-games
  effect: changed
---

`FilterFromBandBoxSelection=yes` on a techno type keeps it out of mixed drag-box selections unless the box contains only filtered types, an additive (Shift) band extends a selection that already contains a filtered type, or Alt is held. `[Options] FilterBandBoxSelection=` in `sun.ini` (on by default, row Filter box selection on the Controls options page) toggles this filter.

After filtering, selection triggers still run while voices are muted, and only the first newly selected object that remains valid speaks; Shift bands do not re-acknowledge already-selected objects. `BoxSelectSkipsHarvesters` shares the same filtering, Shift, and Alt rules and no longer alters `SelectView`, which keeps its original eligibility and voice behavior.

Definitive's `rules.ini` flags transports (`APC`, `SAPC`, `ORCATRAN`, `TRNSPORT`, `DSHP`, `BUS`, `LOCOMOTIVE`, `TRAINCAR`, `CARGOCAR`, `PICK`, `CAR`, and `WINI`) with `FilterFromBandBoxSelection=yes`. Saves store the flag from save format `0x000255`; older saves load with it off.
