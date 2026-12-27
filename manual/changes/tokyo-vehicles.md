---
title: Rig and light Tokyo Blue-Zone 16-vehicle mixed-era fleet
category: feature
release: 26.12.20
targets:
- type: system
  id: rendering
  effect: changed
- type: system
  id: gpu-world-view
  effect: changed
- type: system
  id: movement-and-terrain
  effect: changed
---

Full engine rigging and lighting integration for the 16 procedural 3D `THEATER_TOKYO` Blue-Zone street vehicles (`[VehicleTypes]` `128..143`, clear of `tokyo_monorail` `120..127` and `YRPARITY.INI` `102..110`):

- **Everyday civilian (8 wheeled, `house` 16..31 remappable):** `TKKBOX` (`128`), `TKKTR` (`130`), `TKSEDN` (`138`), `TKHATC` (`139`), `TKMPV` (`140`), `TKCPEX` (`141`), `TKCVAN` (`142`), `TKCROS` (`143`).
- **Civic emergency (2 wheeled, fixed liveries):** `TKKOBV` (`129`), `TKSHOB` (`131`).
- **2030+ sci-fi craft (6):** `TKKEI` (`132`), `TKTAXI` (`133`, hover, fixed), `TKDELV` (`134`), `TKCLNR` (`135`, turreted), `TKMAIV` (`136`, quad-track + turreted, fixed), `TKSHTL` (`137`, hover).

### Rigging & Physics
- **`code/rules.cpp` (`Apply_Definitive_Wheeled_Defaults`):** Upgrades all 13 wheeled Tokyo vehicles to `CLSID_WheeledLocomotion` in Definitive Edition for smooth front-wheel steering and cornering body lean.
- **`code/idleanim.cpp` (`_Defaults[]`):** Registers `settle / bounce` on the 12 wheeled civilian/Kei/emergency/courier vehicles, `drift,sweep,lift / pirouette` on hovercraft (`TKTAXI`, `TKSHTL`), and `scan,sweep / tremble` on turreted specialty rigs (`TKCLNR`, `TKMAIV`).
- **`code/vehicledeathmath.h`:** Classifies `TKTAXI`/`TKSHTL` as `Hovercraft`, the 12 wheeled street rigs as `LightWheeled`, and `TKCLNR`/`TKMAIV` as `HeavyArmor` + `known_turreted` (enabling turret detachment).
- **3D + Voxel Fallback Assets (`F:/SUN-DEV/dist/_build/tokyo_vehicles/`):** All 16 `HD/Vehicles/*.TSM` meshes pass the `meshvehicle.h` `RIG_VEHICLE` contract (`hull`, `steer_l`/`steer_r`, `wheel_*`, `turret`, and `FLAG_TRACK` `pitch=1.4936` on `TKMAIV`), paired with 18 validated 1x `voxels1x/*.VXL/.HVA` and 18 2x `HD/Voxels/*.VXL` fallbacks (including split `TKCLNRTUR` / `TKMAIVTUR`, with `Turret=yes` and `TurretOffset=-27/-13` in `TOKYO_VEHICLES_RULES.INI` / `TOKYO_VEHICLES_ART.INI`).

### Lighting & Specialty Accents (Render-Only)
- **`code/vehiclelamps_data.h` & `code/vehiclelights_data.h`:** Exact `L = 6.0` leptons/unit headlamp/taillight coordinates from the `2048` baked meshes (`VLAMP_FOUND | VLAMP_PAIR` on the 15 mesh-measured vehicles, `VLAMP_PAIR` on `TKMAIV`). Appended at the tail after `HUEY`/`DSHP` to avoid merge conflicts with `tokyo-monorail-9101`.
- **`code/headlightlook.h` (`Classify_Unit`):** Classic Kei/van/4×4 (`TKKBOX`, `TKKTR`, `TKCVAN`, `TKCROS`) receive warm halogen civilian beams; 2030 EVs, emergency Kei, and hovercraft (`TKSEDN`, `TKHATC`, `TKMPV`, `TKCPEX`, `TKKOBV`, `TKSHOB`, `TKKEI`, `TKTAXI`, `TKDELV`, `TKSHTL`) receive crisp cool-white LED civilian optics; `TKCLNR`/`TKMAIV` receive tight cool-white LED work beams.
- **`code/tactical.cpp` (`HEADBEAM_TYPES[]` & `light_object`):** Enables soft ground headlight washes for all 16 Tokyo vehicles and wires pure render-only `code/tokyovehlight.h` (`TokyoVehLight::Evaluate`) for:
  - `TKKOBV`: alternating crimson/blue-white roof patlite strobe + rear blue responder beacon + ground pulse
  - `TKSHOB`: dual alternating vermilion/crimson fire-rescue roof lightbar + red ground pulse
  - `TKTAXI`: warm amber dorsal *andon* rooftop glow + cool cyan catamaran hover-skirt underglow
  - `TKSHTL`: cool cyan hover-skirt underglow + fore/aft cyan lightblade flares
  - `TKCLNR`: forward UV/cyan sweep apron underglow + aft plasma drum flare + amber municipal sweep strobe
  - `TKMAIV`: Doctor Yellow roof amber inspection strobe
- **Unit Tests:** Added `tests/tokyovehlight/tokyovehlighttest.cpp` (registered in `tests/CMakeLists.txt`) and expanded `tests/vehiclelights/vehiclelights_test.cpp` and `tests/vehicledeath/vehicledeath_test.cpp`.

### `tokyo-join` Merge Note (with `veh3d-gdi`)
When `veh3d-gdi` merges `code/meshvehicle.h`, append the 16 Tokyo stems to `EXHAUST_PLACES[]` with `EXHAUST_NONE` (electric/hover/sonic Blue-Zone fleet) and optionally to `LAMP_PLACES[]` using the exact baked mesh coordinates recorded in `F:/SUN-DEV/work/tokyo/concept/VEHICLES.md`.
