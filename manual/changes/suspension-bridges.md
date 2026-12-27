---
title: Two-lane suspension bridges in the Pacific Northwest
category: feature
release: 26.12.20
targets:
- type: key
  id: SuspensionBridgeShare
  effect: added
- type: system
  id: map-generation
  effect: changed
---

- Added fixed further tile set `FURTHER_SUSPENSION_BRIDGES` (`{180, 5100, 24}`) in `code/halfcliff.h` with `PlainSet::NARROW_BRIDGE` twins (`0..5 -> 0..5`, water piers `6 -> 2` and `7 -> 5`, outer anchorage blocks `8..11 -> NONE`) and `Is_Closed_To_Building` support.
- Added `[General] SuspensionBridgeShare` (default `0`, PNW sets `50`) in `code/isotype.h/.cpp` and wired `Plain_Twin` across `NarrowHigh::Piece`, `CellClass::Is_Tile_Narrow_Bridge`, `rmgroads.cpp`, `rmgroadnet.cpp`, and `gputerrain.cpp`. Added `IsHung` to `NarrowHigh::SpanStruct`; mixed set-102/set-180 anchors return no span.
- Added pure layout math (`code/suspension_math.h`) and render module (`code/suspension.h/.cpp`) matching `SUSPDK` (36 frames), `SUSPWK` (68 frames), and `SUSPTW` (536 frames): solid tower legs/bars with depth write and water mirrors, soft `FF_SHADOW` alpha shadows (`GpuSprite_Set_Alpha_Shadow`), tilted waiting pieces, sunk water slabs, and a depth-tested no-depth-write late pass after ground units and before aircraft (far side -> near rail -> near side at 75% opacity).
- Updated `ArchBridge::Read_Map` to skip hung spans; called `Suspension::Read_Map()` beside `ArchBridge::Read_Map()` on map and savegame load in `code/scenario.cpp`.
- Encoded thin suspension slabs (70 leptons on `T` lanes `0..2` plus interior pier anchors, excluding `across2`) in bit `0` of `SunShadow::DeckReach`, updating `code/sunshadow.h`, `code/gputerrain.cpp`, `code/tactical.cpp`, and `code/shaders/fs_gputerrain.sc` (early-out lowered from `gate - 296.0` to `gate - 86.0`).
- Extended `Draw_Overlays` walk (`Cover_Rise` 178, left `-7,+7`, up `-4,-4`, `xcount +7`, `ycount +8`) and `Hidden_Cover_Near` (`15` rows, tower rise `178`) on maps with hung spans, expanded `Overlay_Render_Rect` / `Redraw_Span` (`230` up, `200` down, `290` sides), and fed `air_tops` (decks, towers, backstays) into `Air_Clear_Pass`.
- Added random map generator placement for PNW hung crossings (1-span `12..16` with bank towers and outer anchorage blocks, 2-pier `20..30` over clear land or open water, symmetric copy parity, barrier and repair-hut avoidance) and bumped `RMG_OUTPUT_REVISION` from `26` to `27`.
- Added `tests/suspension` unit tests and updated `tests/halfcliff/halfclifftest.cpp`.
