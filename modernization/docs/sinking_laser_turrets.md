# Sinking laser turrets (prototype)

Owner (2026-12-05): "Prototype recessed idle laser turrets (maybe use the build animation). Should not affect
gameplay but no instant state change pls." Lane laserturret-1604 (wave 1600).

Code: `code/turretsinklogic.h` (motion, choice, poses; no engine types, tested by `tests/turretsink`),
`code/turretsink.cpp` (side table, enemy scan, own copy of the build-up art), drawn in `building.cpp`
`BuildingClass::Draw_It` (body frame) and `Draw_Extras` (voxel turret), advanced from `tactical.cpp`
`Refresh_Changed_Building_Bodies`.

## What it does

An idle Nod Laser Turret (`[NALASR]`) lowers into its base in two moves: the voxel turret (`LASER.VXL`) retracts into
the top of the pylon, then the pylon goes down into its ground plate by the build-up animation `NALASRMK.SHP` played
backward (frames 20 to 10; frame 20 is the raised body pixel for pixel, frame 10 the empty plate, 2 px a frame).
Rising plays the same in reverse. The lowered turret is the plate with its dark opening.

| | value |
|---|---|
| idle before it sinks | 6 game seconds with no enemy near, no target and health above yellow |
| sinking (all the way) | 2.4 game seconds, the first 35 percent of it the turret retracting |
| rising | 1.4 game seconds |
| rising with a target | 0.4 game seconds (a shot is never held back: the simulation fires as before) |
| enemy watch radius | the larger of its sight and its weapon reach plus 2 cells (7 and 6 + 2: 8 cells) |
| enemy scan | every 4th frame per turret in view, spread by ID; a cell scan of the watch radius |
| lamps and glow while lowered | 25 percent |

What raises it: an enemy vehicle or soldier inside the watch radius (not allied, not a passive house, not fully
cloaked, not underground), a target (`TarCom`), or health at yellow or worse (a damaged turret stays up and shows its
damaged art). What holds it where it is: no power, EMP or switched off (`Lights_Dark`), being sold (the sale's
build-up frames start from the lowered frame), being destroyed. Being built: it finishes raised and waits the idle time.

## Presentation only

Nothing in the simulation is written or read differently. The side table (`turretsink.cpp _Entries`, keyed by building
ID) is advanced on the game clock (`(Frame - 1 + RenderInterp::Alpha()) / 15`), so it stops while the game is paused and
follows the game speed; it is cleared with `RenderInterp::Clear` (scenario start, load) and never saved or checksummed.
The enemy scan only reads cells and objects. The simulation's build-up art is demand loaded and freed after use, and
`BuildingTypeClass::Get_Buildup_Data` writes the type's construction animation timing, so the drawing side loads its
own copy of the build-up SHP once per type and theater (as GARFLAG.SHP is loaded) and never calls it.

Only turrets in or near the view are advanced, once per drawn frame; one that comes back into view takes its state at
once (it is not animated where nobody sees it). The cached body is redrawn through the body key when the frame changes.

What follows the pose: the body and its shadow frame, the voxel turret (moved down and clipped at its foot line,
hidden once inside), the selection box and the health bar (`TechnoClass` draw functions, height scaled to what still
stands), the structure lamps and the emissive glow (scaled, and scanned from the frame drawn), and the building
collapse effect (`collapsefx.cpp`). Fogged turrets are drawn from their fog record as before (raised).

Only in the modern visual mode; the classic look draws the turret as before.

## Option

Options screen, Video page, group "Lights and structures": "Sinking laser turrets" (`[Video] SinkingLaserTurrets`,
default yes), with a hover text.

## Bench keys

`[Benchmark] SinkForce=0..1` holds every turret at one sink amount; `SinkTune=travel:foot` replaces the turret's travel
and foot line (pixels at zoom 1); `Raid<n>=TYPE:x:y:toX:toY:frame:backFrame[:count]` sends enemy units of the first
computer house to a cell and back; `BldEvent<n>=sell|hurt|off|on:x:y:frame[:percent]` acts on a structure (code/viewdiag.cpp).

## Evidence (2026-12-05)

Simulation identical to 26.12.2 over 3000 frames with 48 turrets and three computer houses, and identical with the option
on or off over a 900-frame fight; frame time at 3840x2160 with 48 turrets in view not worse (lower while they are down).
Details and pictures: `_triage/progress-laserturret-1604.md`, `_triage/shots-fixes-1600/laserturret-1604/`.
