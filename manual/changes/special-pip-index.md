---
title: Allow custom special insignia pip frames
category: feature
release: 26.12.18
targets:
- type: key
  id: SpecialPipIndex
  effect: added
---

Adds `SpecialPipIndex=` (default `-1`) on techno types to pick a frame from `PIPS.SHP` for the special insignia slot without changing healer behavior, visibility checks or veterancy insignia. Out-of-bounds indices suppress drawing safely.
