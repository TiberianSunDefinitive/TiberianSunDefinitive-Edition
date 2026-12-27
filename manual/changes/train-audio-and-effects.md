---
title: Add monorail spatial audio hooks and presentation effects
category: feature
release: 26.12.20
targets:
- type: system
  id: audio-options
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
---

Monorail trains now drive presentation-only spatial audio hooks and visual effects without altering simulation state.

- `Ambience` adds `EVENT_TRAIN_HORN`, `EVENT_TRAIN_CROSSING_BELL`, and `EVENT_TRAIN_BRAKE` (profiles `Train_Horn`, `Train_CrossingBell`, `Train_Brake`, gracefully silent when absent from `SPATIAL.INI`), boosts metallic resonance on rail bridges (`IsOnBridge`, `NarrowHigh::Is_Rail_Deck`, `Is_Overlay_Rail_Bridge`), muffles audio inside or beside tunnels, and emits horn and crossing-bell cues on off-map entry, tunnel exit, and grade-crossing approach.
- `ShaderFX` renders alternating amber/red grade-crossing warning beacons and point lights when a visible locomotive approaches within 12 cells or occupies a crossing (also fed by `RailTraffic::Collect_Warning_Crossings`), emits blue-white electric guide-rail contact arc sparks on curves (`OVERLAY_TRAIN_05..12`) and `MonorailSlopes`, and adds subtle dusk/night cabin window spill on visible `TRAINCAR` units.
