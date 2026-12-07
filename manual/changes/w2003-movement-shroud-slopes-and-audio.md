---
title: Shroud movement fallback, War Factory wheeled exit, ROT car turning, slope Tiberium/veins, and ice/water audio
category: fix
release: 26.12.9
targets:
  - type: system
    id: movement-and-terrain
    effect: changed
  - type: key
    id: WheeledCarTurn
    effect: changed
  - type: key
    id: Locomotor
    effect: changed
  - type: system
    id: tiberium
    effect: changed
  - type: system
    id: veins
    effect: changed
---

Fixes movement in shroud, wheeled factory exits and turning, slope Tiberium/vein growth, and spatial ice/water audio (`foot.cpp`, `scroll.cpp`, `building.cpp`, `unit.cpp`, `tacitus.cpp`, `wheel.cpp`, `wheelturn.h`, `drive.cpp`, `cell.cpp`, `overlay.cpp`, `isotype.cpp`, `ambience.cpp`, `map.cpp`, `infantry.cpp`, `object.cpp`):

- **Shroud movement and selection guard**: adds an unzoned `Nearby_Location(..., -1, ...)` fallback in `FootClass::Move_Order` when orders target shrouded ground, and skips selectable object picking under shrouded cells in `ScrollClass::Resolve_Point`.
- **War Factory exit and smooth ROT wheeled turning**: includes `CLSID_WheeledLocomotion` alongside `CLSID_DriveLocomotion` in factory exit routing (`Do_MISSION_UNLOAD`, `UnitClass::Assign_Destination`) and Tacitus ground-carrier checks; updates `WheeledLocomotionClass` (`WheeledTurn`) to accept `MOVE_CLOAK` cells (`Is_Car_Arc_Cell_Enterable`), execute `ROT`-calibrated smooth forward turns up to `90°` (`ROT_Turn_Blend_Steps`, `FORWARD_ARC_1CELL`/`2CELL`), and pivot cleanly in place for sharp or reversing turns instead of K-turn tracks.
- **Slope (`Ramp 5..16`) Tiberium and vein spreading/rendering**: permits Tiberium germination and overlay marking up through `RAMP_STEEP_SW` (`Ramp <= 16`, mapping `Ramp 1..4` to slope frames and `Ramp 5..16` safely onto flat variety frames) and allows veins to spread across `Ramp <= 16` (triggering `Trigger_Veins()` on flat ground only), while consistently invalidating theater GPU terrain caches on tile load.
- **Spatial ice-cracking and water-sploosh audio**: emits positional `Sound_Effect(..., pos)` on ice cracks and breaks (`Crack_Ice`, `Break_Ice` with `VOC_ICECRAK1..3` fallback), spatial `VOC_SSPLASH1..3` splashes + `SplashList` animations for units/infantry entering or breaking into water, `Update_Water_Entries` spatial entry splashes (`1200 ms` per-object cooldown, hidden under shroud/fog), and cliff collapse `Ambience::EVENT_COLLAPSE` audio.
