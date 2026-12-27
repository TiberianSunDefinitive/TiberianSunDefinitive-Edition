# Displaced water (waterdisp-6301, 2026-12-21)

`[Video] WaterDisplacement`, default on, row "Moving water". Render only: no simulation state, no simulation random numbers, nothing read back from the GPU.

## The field

- `code/waterdispmath.h` is the pure half (tested by `tests/waterdisp`), `code/waterdisp.cpp` the GPU half, `code/waterdisp.h` the calls other files make.
- Map-cell space, 8 texels a cell, wrapped (a texel's place is its map coordinate modulo the side), blocks of 8 cells, 8 to 32 blocks a side. A wider view than that switches the effect off.
- RGBA16F: x, y the fast layer's height now and a step before; z, w the slow layer's. A second R8 target holds foam. The fast layer (0.18 cells a frame) carries blasts and the dam's wave; the slow one (0.034) is slower than any hull, so its waves close into a wake.
- 2 fixed steps a game frame, at most 5 a picture; paused game, no step. 600 steps after the last push the field is level and nothing is drawn.
- The shore is `Water_Depth_Build`'s fine depth map: land reflects, beaches take waves in, steep banks throw them back.

## Passes (six views before every view that draws water, `VIEW_WAVES`)

Only blocks near something that pushed lately are stepped (`Reach`, up to 26 cells round it) and only those the view can show; a block outside is written level once and then rests. `fs_wdstep` + `fs_wdpush` (one view a step), then `fs_wdresolve` (slope over the ground, height, foam) + `fs_wdsplat` (the crest at each hull's drawn place). Read by `fs_gputerrain` (slot 7), `fs_waterfx` and `fs_worldlight` (slot 8) through `s_waterDisp`/`u_waterDisp`. The water field and flow textures share one texture since slot 7 was needed (`WATER_FIELD_UV`, `WATER_FLOW_UV` in `water_common.sh`).

## Who pushes

Every call stands behind that effect's own visibility test, so shroud, fog, cloak and tunnels show nothing.

| Source | Call | Place |
|---|---|---|
| Amphibious hulls | Hull | `shaderfx.cpp` Hover_Cushion |
| Hover craft | Press + weaker Hull | same |
| Explosions on water | Impact | `shaderfx.cpp` Begin_Fireball |
| Shell splashes | Impact | `shaderfx.cpp` Render_Water_Splash_Anim |
| Low aircraft (under 4 levels) | Press | `shaderfx.cpp` Draw_Aircraft |
| Dropships | Press, Impact at touchdown | `shaderfx.cpp` Draw_Dropships, Draw_Drop_Blasts |
| Sinking wrecks | Impact + Press | `collapsefx.cpp` Draw_Reactive_Water_FX |
| Bridge pieces | Impact | `damagefx.cpp` Draw_Fallen_Pieces |
| Dams (`CTDAM`) | Breach + spray and mist | `collapsefx.cpp` Note_Dam, Draw_Dam_Breaks |

The dam's downstream side is found from the ground round it (`Find_Dam_Sides`): the higher water is the reservoir.

## The dam's wall

`code/dambreakmath.h` (tested by `tests/dambreak`) cuts the wall in the dam's own 240 x 168 picture into 13 x 5 blocks. The break starts at the hole of the damaged picture (`BREACH_PX`) and runs outward (`SPREAD_PX`); each block bulges, is pushed downstream, falls, and is cut at the river's row under it. `collapsefx.cpp` Draw_Dam_Picture draws a block as the affine image of its piece of the picture, with darker copies set back for the concrete's depth; Draw_Dam_Effects draws the flood (`fs_cfx.sc` kind 36, corners along the falling water's path), splashes and dust. The river painted at the dam's foot fades out, and the real waterfall tiles behind show when the flood has settled. Another picture size, a dam without a river, or a dam facing elsewhere than +X collapses as any structure.

## The river at a standing dam's foot

Four things made a hard line there, each removed at its source. `Dry_Picture` (`dambreakmath.h`, called once from `BuildingTypeClass::Get_Image_Data`) takes the painted river and banks out of CTDAM.SHP in memory; a picture that is not the stock one is left alone. `Water_Mist_Open` (`gputerrain.cpp`) keeps the hidden waterfall's mist closed. `Dam_Foot_Update` lists the foundation cells whose waterfall tile is water on the river's side (bank tiles stay): they are drawn with the tile of the nearest river cell and count as river in the water field. `AnimClass::Draw_It` skips the spray animations of a dammed fall (`GpuTerrain_Fall_Is_Dammed`). The list is rebuilt every frame from the standing dams and the dams remembered under the fog (`FoggyObjects`), so a dam lost out of sight gives nothing away; it also serves the classic look, where the river tile is drawn without the water treatment.

## Tuning

The look constants stand at the top of `waterdisp.cpp` (heights in ground pixels), wave speeds and damping in `waterdispmath.h` (the test checks that both layers stay bounded). GPU time is `gv_waves` in FRAMEPROF.TXT.
