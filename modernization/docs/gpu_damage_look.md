# Damage look of bridges, walls and other destructible assets (damage-1213)

GPU world view, true-colour look only. Presentation only: it reads the map's own state (overlay frames, wall stages, tile flags, health) and writes nothing the simulation, a save, a recording or the network reads. Built and unit tested; not run in game.

Study of what existed and what was missing: `docs/_triage/progress-damage-1213.md`, section 1. In short: buildings already had the standing damage look (`gpu_combat_effects.md` section 23); bridges, walls, fences and terrain objects had none, and tech and civilian structures only the metal version.

## Option

Row "Damage detail" on the video options page (`Options.DamageDetail`, `[Video] DamageDetail=yes`). It is new: the existing damage control is only the Developer page slider "Damage, blood and repair" (`DEVLOOK_DAMAGE`), which this look also multiplies. Off: everything below is skipped and buildings keep the old metal look.

## Where each asset's stage comes from

| Asset | Stage source (`code/damagelook.h`) | Drawn through |
|---|---|---|
| High bridge deck, rail bridge deck | `OverlayData` frame: 0-3 whole, 4-5 stage 1, 6 stage 2 (sags), 7-8 stage 3 (broken end) | `CellClass::Draw_Overlay`, sprite tag |
| Low bridge | overlay id 01..28 (`Low_Bridge_Look`): whole, damaged (sags), flank or gap (broken) | same |
| Bridge head tile | `CellClass::IsBridgeDamaged` | GPU terrain pass has no per-tile damage input, so a decal quad (`GPU_CFX_DECAY`, `fs_cfx.sc` kind 22) on the ground list |
| Wall, fence, sandbag, barbwire | `OverlayData >> 4` over `DamageLevels - 1` | `Draw_Overlay`, sprite tag |
| Gate, wall tower, laser post, tech structure, wooden building | building health (as before) with the material from the building's `Armor` | building tag in `DamageFX::Begin` |
| Tree, rock, Tiberium tree | `TerrainClass` health ratio, 97% down to 15% | `TerrainClass::Draw_It`, sprite tag |
| Firestorm wall, repair hut, veinhole, crates, pavement, rubble | not changed (no health bar rule, immune, own effect, no state) | |

## Look (fs_gpusprite.sc `Damage_Structure`)

Modes of the existing damage tag: 0 metal, 1 flesh, now 2 concrete, 3 wood, 4 rock, 5 bridge deck, 6 steel. Per pixel the baked spec nibble blends bare grey metal (shiny pixels) against stone chips (matte). Terms: grime and darkened surface, crack seams (two scales, split along the grain on wood), chipped patches, charring on wood, exposed rebar bars and rust-orange or steel tint on decks and girders from 30% damage, scorch at the last hit (reuses the building hit blot; 60 game frames, 4 s). Stage before collapse (cue 1): a 7% darkening dip with a slow flicker on the render clock. Broken end (cue 2): ember specks on the render clock. The pattern is in world-fixed pixel axes (anchor = the map origin at the piece's height), so bridges and walls read continuous across cells and stay put while scrolling. It runs before the sun shading and light pass, so night, storms and lamps light it like the art.

## Effects (damagefx.cpp)

* Stage change: seen only for a piece first seen at a lower stage (first sight is a baseline), 4 dust puffs for 1.6 s and 5 chips falling to the ground, in the dust colour of the material.
* Broken ends (stage 3 pieces, damaged head tiles): a glow dot and a thread of smoke on the render clock.
* Hit scorch: `DamageFX::Cell_Hit` from `Explosion_Damage` for walls and low bridges, and `Bridge_Hit` for decks (the 3 s deck stain stays).
* Clock: `RenderInterp::Wall_Seconds` (`Spawner_Render_Clock_Ms` in checksum mode). The shader reads `u_spriteFx[0].x`, set by `SpriteFx_Ensure_Frame`.
* Map edge and shroud: effects are emitted only where `Visible()` (in the local radar, mapped, not fogged); sprite tags inherit the pass's shroud and depth handling.

## Tuning constants

`damagelook.h` `Look`: `START_HEALTH` 0.95, `FULL_HEALTH` 0.10, `STAGE_FIRST` 0.30, scales (structure 1.00, bridge 1.05, wall 0.95, fence 0.80, terrain 0.90, tree 0.70), `TERRAIN_START` 0.97, `TERRAIN_FULL` 0.15, `HIT_FRAMES` 60, `CHANGE_LIFE_S` 1.6, `CHANGE_PUFFS` 4, `CHANGE_DEBRIS` 5, `CHANGE_PUFF_A` 0.30, `CHANGE_DEBRIS_A` 0.80, `MAX_CHANGES` 48, `SMOULDER_GLOW_A` 0.35, `SMOULDER_SMOKE_A` 0.22, `MAX_SMOULDERS` 40. Shader: dark 0.30 + 0.06 deck + 0.08 wood, crack darkening 0.70 (0.55 on rock), chip mix 0.55 + 0.30 metal, sag dip 0.07 + 0.05, ember 0.45. Decal (kind 22): scorch 0.55, chip 0.35, crack 0.55.

## Limits

Nothing was seen on screen. Bridge middle tiles (the ground under the span) are not decorated: their art was not inspected. Pattern continuity is in screen axes, not a 3D surface. The head decal is an ellipse-diamond over the tile, on ramps it does not follow the slope. Walls drawn as buildings (gates) keep the per-building anchor.

Files: `code/damagelook.h`, `code/damagefx.h/.cpp`, `code/shaders/fs_gpusprite.sc`, `code/shaders/fs_cfx.sc`, `code/gpucfx.h`, `code/spritefx.*`, `code/cell.cpp`, `code/terrain.cpp`, `code/combat.cpp`, `code/options.*`, `code/shellsetup.cpp`, `tests/damagelook/`.

## Cliff collapse (cliff-1229)

GPU world view, true-colour look, under the same "Damage detail" option (off restores the instant swap exactly). Built and unit tested (`tests/cliffmath`); not run in game. Study: `docs/_triage/progress-cliff-1229.md`.

The simulation is unchanged: `MapClass::Collapse_Cliff` swaps the tile for slope pieces in one frame, rebuilds zones and throws its sprite debris with the simulation's random numbers. The first line of it calls `CliffFX::Collapse_Begin` (`code/cliffcollapse.cpp`), which only copies the intact face's cells (tile, subtile, height, variation), the fall direction (the lowest side of the footprint), the dust colours and the chain, into render state. Cliffs have no health: a qualifying hit with `CollapseChance` 100 collapses them at once, so the lead-in is a 0.32 s tremble that starts on the collapse frame, not a damage state.

* Old face: `GpuTerrain_Prepare_Tactical` calls `Emit_Cliff_Ghosts` after the tiles: each cell of the old face is drawn again at its old place and height, eight times (one per slab), shifted by the slab's whole-pixel offset, with `Ghost_Flag(slab, q)` added to the instance flags (`flags / 8192 = 1 + slab + 16 q`). `fs_gputerrain.sc` keeps only that slab's pixels (strata blocks cut by cell and position), opens Worley cracks over the lead-in, coats the rock with dust (white in the snow theatre) and erodes it with noise over the fall. The rock that falls is the old tile's own pixels; the new ground, already in the cells, shows beneath. Depth tests as the original tile (2 units toward the viewer), so units in front and behind keep their order; shroud and fog follow the light target at the drawn place and a cell not visible is skipped; the map edge fade applies to it like any tile.
* Timeline on the render clock (`RenderInterp::Wall_Seconds`, game time in checksum mode): tremble 0.32 s; slabs let go over 0.5 s and each slides 1.05 s down the fall line (46 px slide, 34 px drop at full size); dust front, 26 bouncing chunks, ground ring and its bend (`GpuPost_Fx_Scene_Ring`), a brief pressure shimmer (`GpuPost_Fx_Scene_Heat`), a warm flash light (`GpuLight_Add` flash, halved by Reduce flashes), then haze thinning over 8 s, scree and scorch fading over 20 s, settled stones (map-fixed ground decals) for 60 s and pale fresh-stone marks on neighbouring intact sections for 30 s.
* Chain: a collapse within 16 cells and 60 game frames of a chain's first joins it; it waits 0.045 s per cell of distance (cap 0.7 s, less the real gap) with its old face standing, and the event size grows 22% per section (cap 2x). Everything is a hash of positions, never the random generator.
* Colours: the radar colours of the old face and of the ground below the foot (`CellClass::Cell_Color`) lifted to dust, desaturated, with the Firestorm crystal, swamp and mould ground tinted by their own colours (swamp dust is thinner and shorter), and snow or ice turned to powder (75% to white, thinner, hangs 25% longer).
* Shake: no usable camera shake existed (`Shake_The_Screen` is a stub, `GScreenClass::ScreenX/Y` is saved state nothing writes). `CliffFX::Shake` adds a render-only offset to `Drawn_Shake_X/Y` in `gscreen.cpp`, at most 3 px, falling with distance from the view centre, only with the existing Screen shake accessibility option. No new option.
* Sound: unchanged. The collapse already plays the `[Collapse]` ambience sample `x5a_bcollapse` (`SPATIAL.INI`, Ambient sounds on, one per 1.5 s) and the debris sprites carry `EXPNEW15` / `EXPNEW12` reports. Nothing is played by the effect.
* Scale by `DEVLOOK_DAMAGE` (Developer page "Damage, blood and repair").

Tuning constants: `code/cliffmath.h` `CliffMath::Look` (all of the above and `DUST_A` 0.44, `DUST_LIFE_S` 2.6, `HAZE_A` 0.20, `CHUNK_*`, `RING_*`, `LIGHT_PEAK` 0.55, `SHAKE_PX` 3, `SCREE_A`, `RUBBLE_FULL` 34, `EDGE_A`, `EVENT_POOL` 12). Shader constants in `fs_gputerrain.sc` (crack widths, strata 20 x 13 px, dust 0.55, dissolve 0.55 .. 1).

Limits: with `CollapseChance` below 100 a failed roll shows nothing (no hook on the failing branch). The pieces are axis-aligned shifted copies, not rotated. Depth and slab layering against the new slope were reasoned from the depth test (LEQUAL, smaller is nearer), not seen. The slabs of the old face show only in the GPU world view in true colour; the classic view keeps the instant swap. The shake is applied where `gscreen.cpp` presents with an offset; whether the GPU present path takes it was not checked. Files: `code/cliffmath.h`, `code/cliffcollapse.h/.cpp`, `code/gputerrain.cpp/.h`, `code/shaders/fs_gputerrain.sc`, `code/map.cpp`, `code/combatfx.cpp`, `code/tactical.cpp`, `code/gscreen.cpp`, `tests/cliffmath/`.

## Soil collapse and raise (soilfx-2105)

GPU world view, under the same "Damage detail" option and `DEVLOOK_DAMAGE` scale as the cliff collapse; off restores the instant change. Presentation only: the simulation changes the ground at once as before, and nothing here is saved, read by the simulation or drawn from its random numbers. Progress notes: `docs/_triage/progress-soilfx-2105.md`.

* Hook: `Write_Deformed_Cell` (`code/smartdeform.cpp`) is the only place play changes a cell's height, ramp and tile. It calls `CliffFX::Soil_Begin` before the write (copies the tile, subtile, variation, height and mean corner level) and `CliffFX::Soil_End` after it (`code/cliffcollapse.cpp`). Its callers are every cause: `MapClass::Deform_Terrain` and its deferred half (warheads with `Deform=` in `Explosion_Damage` and `Wide_Area_Damage`, the ion storm bolt through `Rule->IonStormWarhead`, meteors in `anim.cpp` and `vanim.cpp` through `CraterLevel`) and `Apply_Corner_Levels` (the pavement levelling tool, `paveplan.cpp` `Write_Ground`). The one other in-play height writer, the pit a veinhole monster sinks when its overlay is placed after the scenario has started (`VeinholeMonsterClass(Cell)`, `code/vein.cpp`), calls the same pair with `CAUSE_VEINHOLE`. A `CliffFX::SoilCause` scope at those call sites labels the cause for the look and the debug log line `[SOILFX] <cause> <look> at x,y`; a crater's deferred half keeps the first half's cause.
* Grouping: cells changed within 5 cells and 8 game frames of an event's last cell join it (up to 96 cells, 24 events); a later cell starts later by its frame gap.
* Lowered ground (`LOOK_COLLAPSE`, any cause but levelling): the old tile is drawn again at its old height through `Emit_Cliff_Ghosts` with `SoilMath::Soil_Ghost_Flag` (`gk` 8..15, preserving the tile's ground surface `Kind` and fixed isometric footprint depth `base_depth - 1` so dropping soil sinks behind foreground crater rims rather than floating over them, ignoring post-crater neighbor heights in `Sheet_Slope_Light` / `lat_slope`, clipping unmoved outer rim corners via the 4-bit `CornerMask`, and fracturing into continuous map-space Worley polygonal dirt clods that crumble inward from their edges). It trembles 0.22 s, the clods let go over 0.3 s and each drops 0.85 s straight down by the height the cell lost on screen (at least 5 px), so the new ground shows beneath. A ground dust ring spreads 0.7 s from the event's middle (300 leptons for one cell, growing with the root of the cells), and a low dust bank (5 + 2 per cell puffs, 24 to 70 leptons above the ground) gathers over 0.8 s and drifts with `IonStormClass::Render_Wind` at 36 leptons a second (doubled in a gale) while it thins out over 10 s (12.5 s for snow powder).
* Raised ground and every levelled cell (`LOOK_RAISE`): the cell's current tile (pavement laid in the same frame included) is drawn heaving 2 to 6 px above its place (3 px per level changed), with the lead-in crack codes while it is up, and settles with a small rebound by 1.1 s; slabs start up to 0.12 s apart. Low earth and dust puffs (4 per cell, 80 at most) roll out 190 leptons from each cell over 2.4 s and clods (3 per cell) tumble off its edges for 1.2 s.
* Colours: the cell's radar colour lifted to dust as for cliffs (`CliffMath::Material_For`), with the Firestorm ground kinds and snow powder.
* Bench demonstrator (hidden): `[Benchmark] SoilDemo0..7=<blast|storm|meteor|veinhole|level>:<frame>:<x>:<y>[:<x1>:<y1>]` (`viewdiag.cpp`) makes the change through the game's own path: an HE `Explosion_Damage` of 1000, ion storm bolts until the cell moves, a METEOR01 impact, or `PavePlan::Bench_Level` (a GAPAVE drag's levelling without paving or paying).

Tuning constants: `code/soilmath.h` `SoilMath::Look`. Tests: `tests/soilmath`. Files: `code/soilmath.h`, `code/cliffcollapse.h/.cpp`, `code/smartdeform.cpp`, `code/combat.cpp`, `code/anim.cpp`, `code/vanim.cpp`, `code/paveplan.cpp/.h`, `code/vein.cpp`, `code/gputerrain.cpp` (ghost buffer 512 pieces), `code/viewdiag.cpp`.

## Bridge repair build-in (bridgefx-1253, reworked fxpolish-1269)

GPU world view, true-colour look, under the same "Damage detail" option (off restores the instant swap). Presentation only: the simulation repairs the span in one call as before and the bridge is passable at once.

The owner (2026-12-03): "I would just want the bridge segments to appear in a sequence. If it's a partial rebuilt, the missing segment appears. Ideally from the side of the engineer repairing the bridge." The block-scatter reveal with its warm edge (bridgefx-1253) is gone.

* Record: `MapClass::Repair_Bridge` and `Repair_Train_Bridge` open a `DamageBridgeRepairScope` with the hut's cell; the places that restore a deck (`Repair_High_Bridge_Span`, the train span, `Repair_Low_Bridge_EW/NS`) call `DamageFX::Bridge_Built(cell, before)` with the cell's overlay before the repair. Only a deck that was missing (`before` is `OVERLAY_NONE`) or a low bridge's gap piece (27, 28: `BridgeBuild::Low_Piece_Comes_In`) takes part; a standing piece (whole, damaged, a broken end, a low bridge flank) swaps at once as in the stock game. When the scope closes, the segments get start times on the render clock: the one nearest the hut (Chebyshev cells) at once, each further cell 0.2 s later (`STAGGER_S`), capped at 6 s (`MAX_DELAY_S`). The record lives in `damagefx.cpp`, is never saved, and a record whose game frame lies in the future (a load) is dropped.
* Draw: `Begin_Cell` (deck, low bridge) and `Begin_Cell_Shadow` (the shadow in `Draw_Overlay_Shadow`) tag a waiting segment (`Build_Waiting`, thirteenth sprite texel y = 1); `fs_gpusprite.sc` discards its pixels. At its start time the record goes and the segment is drawn whole, shadow included.
* Not covered: the ground tiles of heads and middles (the supports under a high bridge) still change in one frame; the classic CPU view and the parity colour mode keep the instant swap.
* Constants: `code/bridgebuild.h` (`STAGGER_S`, `MAX_DELAY_S`, `MAX_CELLS`). Test: `tests/bridgebuild`.
* Bench: `[Benchmark] BridgeTest<n>=hutX:hutY:destroyFrame:repairFrame` (viewdiag.cpp) destroys the bridge beside the hut cell and calls `Repair_Bridge`; it changes the simulation of that run.
