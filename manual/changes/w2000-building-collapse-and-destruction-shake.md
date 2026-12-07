---
title: Expanded structure collapse modes, kind-specific FX lights, and per-type destruction shake controls
category: feature
release: 26.12.6
targets:
  - type: key
    id: CanShakeScreen
    effect: added
  - type: key
    id: ShakeScreenMinX
    effect: added
  - type: key
    id: ShakeScreenMaxX
    effect: added
  - type: key
    id: ShakeScreenMinY
    effect: added
  - type: key
    id: ShakeScreenMaxY
    effect: added
  - type: key
    id: ShakeScreen
    effect: changed
  - type: key
    id: BuildingCollapse
    effect: changed
  - type: system
    id: destruction-and-debris
    effect: changed
---

Expands `[Video] BuildingCollapse` in the GPU world view with four profile-selected collapse animations (`COLLAPSE_SINK`, `COLLAPSE_BLOWOUT` outward ballistic shard shatter, `COLLAPSE_TOPPLE` asymmetric mid-height tower shear/tip, and `COLLAPSE_IMPLODE` internal cook-off blasts and inward buckling), plus kind-specific flashes and dynamic GPU FX lights for power plants (`EFFECT_POWER`), Tiberium storage/refineries (`EFFECT_TIBERIUM`), energy defenses (`EFFECT_DEFENSE`), and C4 demolition kills.

Wires destruction screen shake (`Shake_The_Screen`) through non-desyncing `DestructionShake` stepped offsets (45 ms steps, capped at 24 steps, gated by the Accessibility screen-shake toggle) and adds per-`TechnoTypeClass` controls: `CanShakeScreen` (default `yes`), `ShakeScreenMinX`, `ShakeScreenMaxX`, `ShakeScreenMinY`, and `ShakeScreenMaxY` (default `-8..8`, clamped to `[-128, 128]`).
