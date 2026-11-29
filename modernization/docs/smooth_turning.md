# Smooth turning

Option "Smooth turning" (`[Video] SmoothTurning=`, `OptionsClass::SmoothTurning`, default on). Presentation only: nothing here is
saved, checksummed or read by the simulation, and no save stamp is used. Pure logic is in `code/turnsmooth.h`, tested by
`tests/turnsmooth`. Facts about the engine, with lines, are in `_triage/progress-turn360-1236.md`.

## What it changes

1. Rotation (voxel.cpp `VoxelFacing::Apply`). The body angle comes from `RenderInterp::Lerp` at full 16-bit precision. Before, a
   flat vehicle was snapped to the nearest of 128 cached poses (2.8 degree steps, up to 1.4 degrees off) for the body and its
   shadow. Now a body within `CACHE_SNAP_UNITS` (64 of 65536, 0.35 degrees) of a pose still uses the cache, and any other angle is
   drawn exactly and uncached, which the GPU voxel job and the CPU shadow both accept (tilting vehicles already did). Turrets and
   barrels were already exact. Lighting, shadow, team colour and slope tilt come from the same matrix, so they follow the angle.
   Aircraft and hovercraft use the same call.
2. Motion (renderinterp.cpp `Lerp`, units only). The render keeps the tick before the last one. Between the last two ticks the
   drawn position is a cubic Hermite curve through them with end tangents from the neighbouring steps (steady motion stays a
   straight line). The heading is the simulation's facing nudged toward the curve's tangent.
3. Turret aim is unchanged: the simulation's turret facing, interpolated between ticks, which already tracks the target bearing
   at 16-bit precision.

## Caps and constants (turnsmooth.h)

| Constant | Value | Meaning |
|---|---|---|
| `CACHE_FACINGS` | 128 | pose cache size (voxel.h) |
| `CACHE_SNAP_UNITS` | 64 | body angles this close to a pose draw from the cache (0.35 degrees) |
| `MAX_OFFSET_LEPTONS` | 24 | drawn position stays this far from the straight tick-to-tick line (0.09 cell) |
| `MAX_HEADING_UNITS` | 728 | drawn heading stays this far from the simulation facing (4 degrees) |
| `MIN_STEP_LEPTONS` / `FULL_STEP_LEPTONS` | 6 / 14 | tick step below which the heading is not nudged, and where the nudge is full |

The drawn point is also kept inside one of the two cells the vehicle occupies at the two ticks; otherwise the straight position is
used. A reversing hull is handled by turning the tangent half a turn before comparing. Checksum mode, the classic visual mode and
a dialog hold (alpha 1) draw exactly the tick state.

## What stays as it is

The simulation's facing, turn rate, eight-direction cell movement, firing arcs and timings are unchanged, so units gain no new
manoeuvres; only the drawing is continuous. The drive locomotor already has curved tracks for 45 and 90 degree turns (about 11
leptons per point, facings in 1.4 degree steps); a turn of 135 or 180 degrees has no track and the hull drives straight to the cell
centre and then turns in place at ROT, so the drawing cannot make it sweep without drawing the hull away from its cell. Hover,
mech, walk and aircraft movement already uses 16-bit headings.

Slope tilt still changes in whole simulation frames (a 3 frame ramp timer and rocking angles); it is not interpolated.

## Sprite vehicles

SHP-drawn vehicles have 8 body frames (45 degree steps, `Class->Facings`, unit.cpp:3111) and 32 turret frames. Rotating a painted
frame by up to 22.5 degrees in screen space tilts the picture instead of turning the object, and the shadow and light are baked
into the art, so it would not look acceptable; cross-fading neighbours smears. They are left as they are. In art.ini these are
MMCH, GGHUNT and SMECH (`Voxel=no`), plus the visceroids, jellyfish and limpet drone. They still get the smooth position.

## Decision for the owner: true free-angle movement

Making the simulation move at any angle would be a movement rewrite (see `_triage/plan-flow-field-pathfinding.md`). It would mean
replacing the cell-to-cell path of `Path[]` (24 facings) and the `TrackControl` tables with steering along a smooth route,
replacing one-vehicle-per-cell occupancy with continuous collision, new rules for firing arcs, bridges, ramps, tubes and docking
(refinery and factory tracks), a new save format, and re-tuning every unit's speed and ROT. Pathing would also need a movement
class per locomotor. What it buys: units that cross open ground at any bearing and curve through any corner; what it costs: a
change to every match's outcome, replay and AI timing, and a long balancing pass. The drawing here gives most of the look without
that risk. Nothing of it is built.

## Verification

Built and unit tested only; not run in the game.
