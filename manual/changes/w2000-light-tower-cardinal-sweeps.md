---
title: Light Tower cardinal sweep modes and quiet standby harvesters
category: feature
release: 26.12.6
targets:
  - type: enum
    id: LightBehaviorType
    effect: changed
  - type: command
    id: DeployObject
    effect: changed
---

Expands `LightBehaviorType` with four screen-aligned cardinal sweep modes — `LIGHT_BEHAVIOR_SWEEP_NORTH` (`5`), `LIGHT_BEHAVIOR_SWEEP_EAST` (`6`), `LIGHT_BEHAVIOR_SWEEP_SOUTH` (`7`), and `LIGHT_BEHAVIOR_SWEEP_WEST` (`8`) — aimed along `Dir256` bearings `224`, `32`, `96`, and `160` without snapping the beam.

Clicking a selected player Light Tower or pressing Deploy steps cleanly through six standing modes (`Circle` 360° default -> `Sweep North` -> `Sweep East` -> `Sweep South` -> `Sweep West` -> `Hold` / hover label `stop` -> `Circle`), preserving sweep/hold intruder detection and smooth transition from tracked targets.

Also refines `UnitActivity` idle tracking so standby harvesters mute their ambient engine/equipment loop while idle rather than actively harvesting, unloading, or moving.
