---
title: Limit how far veinhole monsters grow on or beyond slopes
category: feature
release: 26.12.18
targets:
- type: key
  id: VeinholeSlopeReach
  effect: added
- type: system
  id: veins
  effect: changed
---

`[General] VeinholeSlopeReach` sets how many cells a veinhole monster may grow on or beyond slopes outside its three-by-three pit. Its code default is `-1` (unlimited, preserving the original, Classic, and CnCNet rules); `0` keeps growth off slopes altogether. The Definitive rules set `VeinholeSlopeReach=2`.
