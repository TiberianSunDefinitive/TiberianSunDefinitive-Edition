---
title: Curved ramps on Pacific Northwest random maps
category: feature
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
---

Added engine support for Pacific Northwest curved ramps (set `128`, tiles `2700..2899`, reserve `200`; `CVRAMP` stem) per `docs/_triage/plan-pnw-ramps.md`.

## Changes
- Generated pure integer placement/geometry/proof tables in `code/rmgramps_tables.h` from `work/pnw/ramps/ramp_set.json` via `modernization/tools/pnw_ramps/gen_tables.py` (6 earth shapes x 8 orientations = 48 pieces `0..47`, plus 4 road shapes `48..79`, always gated on loaded tile count so only populated earth pieces are placed when `count < 80`).
- Registered `HalfCliff::FURTHER_CURVED_RAMPS` (`{128, 2700, 200}`) in strictly ascending order between `FURTHER_LANDSLIDES` (`127`, `2620`, `80`) and `FURTHER_PALE_GRAVEL` (`131`, `3060`, `80`), updating `FURTHER_COUNT` from `46` to `47`, adding `HalfCliff::Is_Curved_Ramp`, and adding it to `HalfCliff::Is_Closed_To_Building`. `HalfCliff::Is_Slope_Rock` remains false for curved ramps.
- Updated `CellClass::Is_Tile_Cliff`, `MapClass::Is_Tile_Cliff`, and `CellClass::Is_Half_Cliff_Rock` so curved ramp bank cells report cliff/rock (and half-cliff rock for 2-level low shapes) while lane cells report false.
- Extended `code/rockrise.cpp` to read `[SlopeHeights]` for set `128` (leaving tiles without an entry at `RockRise::NONE`).
- Added `code/rmgramps.h` and `code/rmgramps.cpp`:
  - Records straight unjogged full-cliff ramps during `MapRegionClass::Make_Regions` and exchanges eligible groups for `Sweep`, `Wide Sweep`, `S-Bend`, or `Hillside Climb` immediately before `Map.Build_All_Cliffs(0, -1)`.
  - Gated strictly on Pacific Northwest (`BIOME_PACIFICNW` and `THEATER_PACIFICNW`), `Rulesets::Is_Definitive() && RandomMapGen.SeedData.Is_Mended() && !Session.IsWDT`, and all 48 earth pieces loaded with matching dimensions, ramp types, and land types.
  - Restores the full old straight ramp rectangle to the straight cliff height edge (`high_until` with the 1-cell `Build_All_Cliffs` anchor shift), validates room plus a 2-cell halo against other cliffs and water, assigns every stamped cell `region > 0` (low region), enforces exact symmetry (`Rot180` same hand, `SwapXY` mirrored hand, all copies or none), forbids `Hillside Climb` as the sole ramp between two regions, marks piece + 1 cell `HillFlat`, and uses its own deterministic `Random2Class` stream.
- Extended `code/rmghalfcliff.h` and `code/rmghalfcliff.cpp` with `Low Sweep` and `Low S-Bend` swapping for Pacific Northwest half-height plateaus, keeping at least one straight ramp per low hill and preserving exact symmetry.
- Updated `code/rmgholes.cpp` (`Foot_Of_Way` and `Read_Spot`) to follow curved ramp lane cells down to the foot, `code/rmgroads.cpp` to keep roads off earth curved ramps, `code/rmgslopes.cpp` to keep slope runs and stepped escarpments clear of curved ramps plus a 1-cell ring, and bumped `RMG_OUTPUT_REVISION` from `26` to `27` in `code/mapgen.h`.
- Added unit/proof test `tests/rmgramps/rmgrampstest.cpp` (registered in `tests/CMakeLists.txt`) and updated `tests/halfcliff/halfclifftest.cpp` for set `128`.

## Verification
- Tables generated cleanly from `ramp_set.json` (10 shapes, 80 pieces, 5048 cells).
- No CMake build, `ctest`, shader compile, or game run was executed in this worktree per task instructions.
