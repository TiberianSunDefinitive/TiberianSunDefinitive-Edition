---
title: Wheeled car-like multi-cell turning, constrained K-turns, and Developer toggle
category: feature
release: 26.12.7
targets:
  - type: key
    id: WheeledCarTurn
    effect: added
  - type: key
    id: Locomotor
    effect: changed
  - type: system
    id: movement-and-terrain
    effect: changed
  - type: system
    id: developer-mode
    effect: changed
---

Gives vehicles using `WheeledLocomotionClass` (`BGGY` and wheeled units) continuous car-like turning without snapping or stationary pivots when space is clear:

- **Multi-cell arcs and K-turns**: replaces within-cell short-track rubberbanding with forward multi-cell curved paths, wide forward U-turns, and physically constrained 1-cell reverse-then-forward K-turns (`Plan_Car_Turn`, `KTURN_TRACK_BASE`), reserving in-place pivoting for physically boxed-in fallback situations.
- **Continuous heading and sub-step interpolation**: validates track-jump continuity (`Is_Continuous_Track_Jump`), fixes `Track4[31]` raw facing wobble and `Track6[0]` zero-motion stall (`Sanitize_Track_Raw_Facing`, `Should_Skip_Track_Zero`), interpolates smooth sub-step motion (`Substep_Coord_Lerp`), and skips Hermite reversal cusps during K-turn direction changes (`renderinterp.cpp`).
- **Developer toggle**: adds `[Developer] WheeledCarTurn` (default `yes`) and the **Buggy smooth car turning** row on the Developer options page (`DevOptionsType`, `shellsetup.cpp`).
