---
title: Collapsible slopes and openings in the Pacific Northwest
category: feature
release: 26.12.20
targets:
- type: system
  id: movement-and-terrain
  effect: changed
---

Adds engine, presentation, AI, and random-map-generator support for collapsible slopes (set `129`, `CSLOPE`, tiles `2900..2979`) and ramp flanks/openings (set `130`, `SFLANK`, tiles `2980..3059`) in the Pacific Northwest theatre.

## Fixed Tile Sets & Sparse Safety

- `code/halfcliff.h`: Added `FURTHER_BREAKABLE_SLOPES` (`{129, 2900, 80}`, index `25`) and `FURTHER_SLOPE_FLANKS` (`{130, 2980, 80}`, index `26`) in strictly ascending order between `{127, 2620, 80}` and `{131, 3060, 80}` (`FURTHER_COUNT = 48`).
- `PlainSet::RAMP` and `PlainSet::HALF_RAMP` map set `130` flanks to `SlopeSetPieces` (`RAMP01/02/04/03`) and `HalfCliffRamps` (`HRAMP03/04/01/02`).
- `IsometricTileTypeClass::Breakable_Partner` returns `tile + 1` only for intact set `129` tiles where **both** intact and fallen tiles are loaded, have non-empty `Filename` (when `IsFileLoaded`), and return non-null `Get_Image_Data()`. Sparse unpopulated slots (half-height, forest, free) behave as inert rock and never collapse.
- `FURTHER_BREAKABLE_SLOPES` is marked closed to building in `HalfCliff::Is_Closed_To_Building`.

## Collapse Mechanics & Visuals

- `MapClass::Collapse_Cliff` (`code/map.cpp`): Added a dedicated branch for set `129` (stock `dcliff` branches untouched). Computes corner from `SubTile` and tile `Width`, calls `CliffFX::Collapse_Begin` then `Ambience::Event(EVENT_COLLAPSE)`, swaps all cells matching `(intact_tile, SubTile)` preserving `low_ground = cell.Height - intact_rec->Height` and setting `partner_rec->Height` / `partner_rec->RampType` while clearing smudge and overlay. Afterward runs `Fixup_LAT` and `Recalc_Attributes` on piece + 2-cell border, then `Zone_Reset`, `Cliff_Leap_Reset`, `Update_Cell_Subzones`, `TechnoClass::Remove_Target`, `Radar_Background`, dirty rect, and fixed-order deterministic debris draws (one RNG draw per statement).
- `code/cliffmath.h` & `code/cliffcollapse.cpp`: Added presentation-only collapse styles (`COLLAPSE_ROCK`, `COLLAPSE_GRAVEL`, `COLLAPSE_PALE_GRAVEL`, `COLLAPSE_FOREST`). Gravel/pale-gravel/forest disable slab cracks, fade slabs in the first third of travel, double stone count at half radius, extend trickle duration, and tint/scale dust for earth/wetness.

## Predicates, Rendering & AI

- `code/cell.cpp` / `code/map.cpp`: Updated `Is_Tile_Destroyable_Cliff`, `Is_Tile_Cliff` (intact 129 = cliff, fallen 129 = ramp; `Plain_Twin` for `HalfCliffRamps`), `Is_Half_Cliff_Rock` (`Plain_Twin` for `HalfCliffRamps` plus half breakable rock cells), and `Is_Tile_Rock_Slope` (intact 129 yes; fallen 129 and flanks 130 only on `LAND_ROCK`).
- `code/team.cpp`: Replaced hardcoded `DestroyableCliffs` set check in `TMission_ATT_WAYPT` with `trgt->Is_Tile_Destroyable_Cliff()`.
- `code/aiopportunity.cpp`: Moved `looked.push_back(cell)` after `Cliff_Sides` returns true so 5-cell-wide collapsible pieces are discovered.
- `code/rockrise.cpp`: Included sets `129` and `130` in `[SlopeHeights]` loading with appropriate full/half fallback drops.
- `code/gputerrain.cpp`: Preserved HD art for flanks (`130`) and fallen breakable slopes (`129`) alongside `SlopeSetPieces`; marked `Is_Flat_Rock_Cliff` true on the `rim` cells (`y=2` for full N, `x=2` for full W) of standing full breakable pieces only.

## Random Map Generator

- `code/rmgslopes.h`, `code/rmgslopetrees.h`, `code/rmgslopes.cpp`:
  - **Openings:** Gated on PNW + `Rulesets::Is_Definitive() && SeedData.Is_Mended() && !Session.IsWDT`. Marks ramp and tunnel-mouth tiles with `Spot::Opening` and tunnel approach zones with `Spot::IsFootless`, allowing slope runs to reach right up to mouths (end piece) and S/E ramp flanks (plain slope piece) while keeping feet, woods, steps, and falling pieces clear. Prefers starting roughly every second run at an opening and swaps qualifying ramp twins to loaded `SFLANK` tiles (leaving road-carrying lane cells intact).
  - **Collapsible slopes:** Placed before regular runs using a dedicated RNG stream (`terrain_seed ^ 0x43534C50u`), strictly gated on PNW + definitive + mended + non-WDT + loaded intact/fallen pairs matching a loaded full slope kind. Places up to 1 (small `< 11000` cells) or 2 full-height pieces (or 1 mirrored group with all copies or none), checking 5 straight cliff cells, 2 free rows above/below lanes, wrapping 7–18 cell run, distances (`>= 18` starts, `>= 24` tunnel mouths and other pieces), `>= 15` cells saved over an existing route (`RMGTravel`, tunnel links included), `Is_Way_Left` standing, and `RMGTunnels::Is_Fair_Way` / `Are_Fair_Shares` fallen.
- `code/mapgen.h`: Bumped `RMG_OUTPUT_REVISION` from `26` to `27`.

## Tests

- Updated `tests/halfcliff/halfclifftest.cpp` for sets `129` and `130`.
- Added `tests/rmgopen` (`CMakeLists.txt` + `rmgopentest.cpp`) covering fixed indices, sparse partner checks, cell swap math, AI `Think_Cliffs` discovery, flank twin mappings, `Is_Breakable_NW_Rim`, `CliffMath` styles, and `RMGSlopes` opening rules.
