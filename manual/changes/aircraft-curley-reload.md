---
title: Add per-aircraft CurleyShuffle and ReloadRate
category: feature
release: 0.2.40
targets:
- type: key
  id: CurleyShuffle
  scope: aircrafttype
  effect: added
- type: key
  id: ReloadRate
  scope: aircrafttype
  effect: added
---

An aircraft type can now set its own `CurleyShuffle=` and `ReloadRate=`, overriding the `[General]` values for that type. A type that sets neither uses `[General]`. The reload rate applies while a landing pad reloads that aircraft.
