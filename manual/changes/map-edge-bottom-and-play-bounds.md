---
title: Keep the bottom shroud border flat and match elevated north play bounds
category: fix
release: 26.12.9
targets:
  - type: system
    id: gpu-world-view
    effect: changed
  - type: system
    id: map-visibility
    effect: changed
---

The bottom shroud border now holds a straight horizontal feather pulled up to the lowest playable terrain column end (`_GroundReach` in `shroudfx.cpp` and `fs_shroud.sc`) instead of wavering per column. Under Definitive rules (`RuleGate::Flat_North_Play_Bounds`), elevated north cells inside `LocalSize` reveal, target, build, and land via `MapClass::In_Playable_Radar` while keeping Classic `In_Local_Radar(true)` rules unchanged, and `TAction_RESIZE_PLAYER_VIEW` redraws the map and clamps the tactical camera cleanly.
