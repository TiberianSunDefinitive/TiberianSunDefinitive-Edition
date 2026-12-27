# Expanded HD Monorail and Rail System

Tools: `modernization/tools/elevrail/` (`rail_kit.py`, `rail_models.py`, `render_rails.py`, `pack_rails.py`, `generate_ini_and_testmap.py`).
Engine header & unit test: `code/elevrail.h`, `tests/elevrail/elevrail_test.cpp`.
Staged build output: `dist/_build/elevrail/`.

## 1. Visual Language and Scope

All rail assets are procedurally modeled in Blender 3.6 and rendered with Cycles OPTIX at 4x (192x96 px/cell) for both Temperate (`TEM`) and Snow (`SNO`), then packaged as 4x `.TC32` true-colour sidecars, 4x loose HD terrain overrides, and quantized 1x 8-bit `.TEM`/`.SNO` fallbacks:

- **Upscaled/modeled ground rails**: `TRACKS01..12` (4 straights + 8 curves, `96x72` 1x / `384x288` 4x) and `Tslope01..04` (`MonorailSlopes`, TileSet 48) with crushed ballast, dark steel sleepers, brushed steel running rails, and the signature Tiberian Sun cobalt-cyan maglev center strip (with `.TC32` emissive channel).
- **Cutscene elevated monorail viaducts (`TRAINROB.VQA` design)**: open-skeleton heavy central I-beam spine, periodic cantilevered V/Y-shaped steel outrigger yokes, twin outer running rails, and center maglev strip across all 12 track orientations (intact + damaged frames, `144x144` 1x / `576x576` 4x).
  - `ERAILH` (`OVERLAY_ELEVRAIL_HALF`, slot 251): **Half Cliff height (+2 levels, 208 leptons)** matching `HalfCliff::LEVELS = 2`.
  - `ERAILM` (`OVERLAY_ELEVRAIL_MAX`, slot 252): **Max Cliff height (+4 levels, 416 leptons)** matching `BRIDGE_CELL_HEIGHT = 4`.
- **Transitions to ground (`ERAILR`, `OVERLAY_ELEVRAIL_RAMP`, slot 253)**: 4 climb directions (`0=E:+X`, `1=W:-X`, `2=S:+Y`, `3=N:-Y`) x 4 modular elevation steps (`0: 0->1` concrete ground abutment, `1: 1->2` lower span to Half height, `2: 2->3` mid span, `3: 3->4` upper span to Max height), packed as `OverlayData = dir * 4 + step` (`144x192` 1x / `576x768` 4x).
  - Composes Ground -> Half (2 cells), Half -> Max (2 cells), or continuous Ground -> Max (4 cells), with deterministic integer Z interpolation across each cell.
- **Indiscriminate support pillars (`TerrainTypes` with `RailPillar=yes`)**: tapered concrete-and-steel slotted A-frame pylons modeled after `TRAINROB.VQA`, with embedded ground plinths (`z = -0.22` to prevent floating on slopes or water) and top saddle capitals cradling the monorail spine:
  - Half cliff (2 levels): `RPILH1` (EW), `RPILH2` (NS), `RPILH3` (Universal cruciform/octagonal for curves/diagonals).
  - Max cliff (4 levels): `RPILM1` (EW), `RPILM2` (NS), `RPILM3` (Universal cruciform/octagonal).
  - Ramp mid-supports: `RPILR1` (1 level), `RPILR3` (3 levels).
- **Six rail tunnel entrance sets (3 architectural styles x Half 2-level & Max 4-level cliff heights, compact 3x3 tiles, fixed tile IDs `1500..1523`, sets `110..115`)**:
  - **Style A — Cutscene Corrugated Arch** (`RTUNA01..04` / `HRTUNA01..04`, roof anims `RTTOPA01..04` / `HRTOPA01..04`): parabolic ribbed corrugated steel arch liner, battered concrete wing-walls, rock shoulders, and hanging icicles in Snow.
  - **Style B — Fortified Industrial Blast-Gate** (`RTUNB01..04` / `HRTUNB01..04`, roof anims `RTTOPB01..04` / `HRTOPB01..04`): battered bunker concrete portal, armored steel blast lintel ribs, hazard plates, roof exhaust vents, and emissive amber/red signal beacons.
  - **Style C — Natural Rock-Cut Cliff Tunnel** (`RTUNC01..04` / `HRTUNC01..04`, roof anims `RTTOPC01..04` / `HRTOPC01..04`): sculpted faceted cliff rock portal with dark steel H-beam mine-shoring ribs and natural scree boulders.

## 2. Engine Behaviour and Compatibility

- **Overlay IDs 251..253** fit inside both legacy 8-bit `OverlayPack` (max 254) and extended 16-bit `OverlayPack`.
- **Single-cell elevated deck footprint**: `CellClass::Set_Elevated_Rail()` marks only the deck cell itself (`IsBridgeDeck`, `IsUnderBridge`, `IsBridgeTraversable`, `IsBridgeSurface`), keeping ground `Flag` and elevated `BridgeFlag` independent so ground units pass underneath and indiscriminate `RailPillar=yes` `TerrainTypes` occupy only the ground monolith slot.
- **Variable deck height**: `CellClass::Bridge_Height_Levels()` and `Bridge_Height_Leptons(Coord)` generalize `BRIDGE_CELL_HEIGHT` / `BRIDGE_LEPTON_HEIGHT` across `object.cpp`, `cell.cpp`, `drive.cpp`, `astar.cpp`, `unit.cpp`, and `tactical.cpp` (GPU sun shadows).
- **Save format**: unchanged (`IsRailPillar` is a rules-type INI flag; existing saves load without migration).
- **Fixed tile sets 110..115 (`1500..1523`)**: loaded via the existing `FixedSet` mechanism in `isotype.cpp`, leaving `HalfCliff` (`1300..1379`), `NarrowBridgeSet` (`1380..1415`), and regional road sets (`1416..1499`) untouched.
- **Tunnel roofs**: `TunnelRoof::Kind_Of` and `TunnelRoof::Plateau_Level(name, anchor_level)` recognize `RTTOP[A-C]01..04` (depth 4) and `HRTOP[A-C]01..04` (depth 2).
