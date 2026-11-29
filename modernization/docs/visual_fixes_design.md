# Visual regression fixes (2026-11-07)

## Tiberium spores across the screen
Cause: screen-space weather overlay in `ion.cpp`. `Weather_Init` falls back to
`WEATHER_TIBERIUM_SPORE` whenever `Scen->IsTibGrowth` (default true): ion.cpp ~576, ~636, ~646.
About 960 dots are placed in pixel space, moved every logic tick, and drawn over the whole
`TacticalRect` (tactical.cpp ~1686). The weather also sets overcast lighting.

Fix:
- Remove the three `IsTibGrowth` fallbacks; spores only when a map sets `[Weather] Type=Spores`.
- Default weather `WEATHER_NONE` (stock TS has no overlay); restore `WEATHER_ILLUM_CLEAR` and
  `Set_Dynamic_Weather_Active(false)` in that case. This also stops rain lightning from
  changing ambient light inside the logic tick.

## Organic Tiberium growth
`Is_Organic_Growth_Active` (tiberium.cpp:364-384) turns on the previous AI's faster growth and
spread whenever `RulesetMode=YRParity`, or via the fallback `MaximumQueuedObjects >= 30`
(default 30). vein.cpp:355/536/1086 use the same switch.
Fix: fallback returns false; a separate opt-in `[General] OrganicTiberiumGrowth=no`.
Simulation change: all peers need the same build and INI. `Spawn_Sprout_Visuals` uses the
shared sim RNG; switch it to a visual RNG if organic growth is kept.

## Unit interpolation
Existing `_UnitInterpolator` defects: pointer-keyed (slot reuse), never pruned, no snap on
unlimbo/teleport, overrides every `Coord_To_Pixel` during an object's draw, wrong tick length
(`FrameTimer` counts 60 Hz units), and does nothing at `GameSpeed=0`.

Replacement (`code/renderinterp.h/.cpp`): render-only table keyed by `AbstractClass::ID`;
capture after `Frame++` before `Sync_Delay` (mainloop.cpp ~462); prune unseen IDs; snap on
jumps over one cell; QPC-based alpha clamped to [0,1] and 1.0 when paused, Classic mode, or
frame checksum; one pixel offset per object applied in the tactical draw loop
(tactical.cpp ~3203-3210) via `Coord_To_Pixel`; optional 16-bit facing lerp for voxels.
Frame pacing: `[Options] RenderFPS` cap in `Sync_Delay` with `timeBeginPeriod(1)`/`Sleep(1)`;
clamp `GameSpeed` to >= 1 outside benchmark mode. Delete modernization
`render_interpolator` and the snapshot types in `opents_voxel_terrain_pipeline.hpp:228-295`.
The sim never reads interpolated values; not saved; not in CRC.
