# Shroud and fog edge smoothing (2026-11-15; built, never run)

Request: "Shaders to smooth fog of war and shrouding edges. Reveal should be pretty quick still." and the standing rule "No shaders should affect GUI."
Nothing was launched or looked at. Build ERRORS:0, shaders compile with `--Werror` (69 outputs), ctest 18 of 19 (`netpacket` fails as before; `gamedirs` and `wdtcontract` not run).

Files: `code/shroudfx.cpp`, `code/shaders/fs_shroud.sc`, `code/shaders/vs_shroud.sc`, `code/shaders/varying_shroud.def.sc` (new), `code/gpupost.cpp/.h` (program), `code/bgfxbackend.cpp/.h` (draw and constants), `code/video.cpp/.h` (constants pass-through), `code/CMakeLists.txt` and `modernization/tools/build_shaders.ps1` (shader lists), `modernization/tools/shroud_edge_model.py` (numeric model used for the figures below; not part of the build).

## 1. Where it runs

`Submit_Shroud_Overlay` (bgfxbackend.cpp) draws the mask. It has three call sites and all three now use the new shader: the GPU world view (`Submit_World_Interface`), the view-off scene path (`VIEW_POST_OVERLAYS`) and the no-scene present path. The mask texels changed meaning, so the fallback path could not keep the old draw; it shows the same smoothed edge as a side effect, not a separate feature. If the shroud program cannot be created, `Backend_Shroud_Overlay_Available` returns false and the classic CPU shroud is used, as before.

## 2. Why the edge looked unsmooth (read from the old code)

1. The mask stored a finished, steep darkness per texel, baked from the distance to the nearest hidden cell square: `1 - smoothstep(0, F, d)` per cell, combined with `max`. The 0.5 contour of that field is the cell staircase itself, only rounded by half a cell. A boundary running flat across the screen is a diagonal staircase of cell diamonds in cell space, so the picture showed those diamonds. Measured on a model of a 45 degree staircase, the 0.5 contour wandered 0.575 cell peak to peak (about 28 px at the base 48 px cell width).
2. Only 4 texels per cell, sampled with plain bilinear in the diamond-projected space. Bilinear is only continuous in value, so a steep baked ramp gets creases along texel lines (facets), which line up with the cell diamonds.
3. The ramp was baked at texel resolution and 8 bits (alpha and haze), then multiplied; dark terrain showed contour steps where the ramp is slow.
4. The ramp is a smoothstep of distance, so it has no hard ends; that part was fine.
5. Reveal fade: 5 simulation ticks for both clearing and covering, applied per cell, so a moving unit revealed cells as 5 tick fades that popped on in cell-sized steps.
6. The map border fade was baked into the same 4-texel bilinear mask.

## 3. What it is now

Mask texel (BGRA8, same size, same tile uploads): `r` haze noise, `g` fog coverage, `b` shroud coverage, `a` unused. Coverage is the cells' eased levels blurred with a separable biweight kernel (`(1-x^2)^2`, C1 at its edge, radius `Rk` cells; exact integral over each cell square, weights sum to 1, tables in `Build_Tables`). The shader (fs_shroud.sc):

- reconstructs coverage with a cubic B-spline (four bilinear taps, C2), so there are no texel or diamond facets;
- turns coverage into darkness per pixel with `smoothstep(c_lo, 0.5, coverage)`: zero slope at both ends, so no visible start or end line;
- evaluates the map border fade per pixel from the ground-level position, with the same formula and box as the old bake;
- combines as before: `alpha = (1-shroud) * (1 - 0.5*fog) * (1-border)`, haze `= tint * noise * (1 - (1-shroud)*(1-border))`, blend `dst = rgb + dst * alpha`;
- adds a dither (below) and discards pixels where nothing changes.

Values (default feather 0.5 cell, from the Options sliders `Feather` via `ShroudFX_Configure`; no new options):

| Value | Setting |
|---|---|
| Kernel radius `Rk` | `clamp(2 x feather, 1, 4)` cells; default 1.0 (std 0.38 cell) |
| `c_lo` | coverage at one feather width into the lit side of a straight edge = `Cdf(-F/Rk)` = 0.1035 at default |
| `c_hi` | 0.5: a straight cell edge is fully dark exactly on the edge, as before |
| Dirty/rebuild neighbourhood | `ceil(Rk)` = 1 cell at default: 3x3 as before. Feather above 0.5 grows it faster than before (feather 1 is 5x5, was 3x3) |
| Fog dim | 0.50, unchanged |
| Border width | `Border` slider, unchanged formula (`smoothstep(0,1,min(dx/bx, dy/by))`) |
| Haze | Cloud look (2026-11-15): tint `0.26 / 0.28 / 0.36` (was 0.085 / 0.095 / 0.125) times `ShroudHaze`; noise spans 0.20 .. 1.0 (was 0.45 .. 1.0) and sums two static octaves (65% broad, half a cell per noise sample; 35% finer, a third of a cell per sample, offset). With `ShroudHaze=0.5` the darkest cloud is about 8 of 255 and the brightest about 33 / 36 / 46. The cloud is baked into the mask `r` channel, so it is map-anchored and never moves; the edge has no drift. Past the mask diamond the same shader draws the same cloud (2026-11-15, note b19-shroud-line): the presenter bakes `Shroud_Haze_Noise` (shroudnoise.h, the function shroudfx.cpp uses) into a wrapped tile of 256 x 256 cells (256 x `sub` texels per side, r = noise, shroud coverage full, no fog) and draws the four outer regions with fs_shroud.sc over it. Before, the outer regions used the plain sprite program with `CloudNoise256` alone, bilinear at two noise samples per cell with no finer octave and no dither, while the mask holds two octaves at two and three samples per cell, so two unrelated cloud fields met along the diamond edges (four straight iso lines in the screenshot; the step along them changes sign, 3 to 5 of 255 rms and up to about 9 locally, against about 1 just beside them). The mask border fade and any later change to the shader now apply on both sides of the boundary|

Edge position and width: a straight edge is centred where it was (fully dark at the hidden cell's boundary, ramp ending one feather width, half a cell by default, into the lit side). Measured on the model: the 0.5 contour of a 45 degree staircase now wanders 0.088 cell peak to peak (was 0.575), about 6.5 times smoother; dark reaches 0.44 to 0.56 cell into lit ground (old 0.50).

### Leak limits (from the model; hidden cells never get lighter than this)

- Centre of any hidden cell, including a lone one: fully black (darkness 1.000).
- Straight edges: no lightening at all inside the hidden cell.
- Convex corners of hidden regions and lone hidden cells: the outermost corner of the cell lightens, to at worst 0.42 darkness, down to 0.19 cell deep on staircases and 0.25 cell deep for a lone cell. That is inside the 0.5 cell feather, and is the rounded corner the smoothing is meant to produce.
- Fog hides nothing beyond a 50% dim, so the same numbers apply to the dim.
- Lit ground: a lone lit cell between hidden ones is darkened at its centre (0.76; was clear), a 1-wide lit strip 0.17 at its centre, a 2-wide strip and larger regions clear. Lit corners of staircases darken by at most about 0.05 to 0.23 at cell centres. A lit disc of radius 5 cells has 72 cells under 0.5 darkness (old 70).

### Gradient and dither

All of it is computed in float per pixel; the only quantisation is the 8-bit scene target. Where transmission changes (`fwidth(alpha) * 80`, clamped), the shader adds interleaved-gradient noise of 0 to 1 level to the result before rounding and takes half a level back out of the haze to keep the mean. Wherever the haze is non-zero the dither now runs at full strength (not only on gradients), because the cloud is itself a slow gradient that bands in 8 bits. Over fog (no haze) the noise has a mean lift of at most half a level inside the gradient. Judge on screen.

### Life (drift)

Coverage gets `0.04 * sin(..) * sin(..)` (spatial period about 3 cells), phase advancing 0.04 rad per simulation tick (one cycle about 10 s at 15 ticks/s). It moves an edge by at most about 0.04 cell, never more than 0.4 x `c_lo` in coverage, so it cannot light or darken ground away from an edge and cannot expose or hide a cell. The phase advances by the same tick delta as the fade (`Frame` plus the render alpha), so it is frozen while the game is paused, and wraps at 5 turns without a jump.

### Reveal timing (15 ticks per second nominal; scales with game speed)

| | Before | After |
|---|---|---|
| Clearing (reveal, fog lifting), 255 to 0 | 5 ticks, 0.33 s | 2 ticks, 0.13 s (b46; was 3) |
| Covering (fog returning, re-shroud), 0 to 255 | 5 ticks, 0.33 s | 6 ticks, 0.40 s |

The blur is spatial only, so it adds no delay to clearing. The mask is rebuilt and uploaded (dirty tiles) every rendered frame, so the overlay adds at most the clearing time to a reveal.

Aircraft reveal (b46-fast-reveal). The late opening around aircraft was the simulation, not this overlay: a flying aircraft calls `Look()` once per second (`SightTimer = TICKS_PER_SECOND`, aircraft.cpp) with `Sight=2`, while an Orca (`Speed=20`, 51 leptons per tick) flies 3 cells in that second, so it outruns its 2-cell disc and the opened area trails behind it. Ground units reveal on every cell entered (`Per_Cell_Process(PCP_END)`) with sight 5 or more, which keeps ahead of the fastest of them. `[General] AircraftLookPerCell=yes` (YRPARITY.INI only; code default off) sets the timer to `256 / Apparent_Speed()` ticks, 1 to 15 (Orca: 5), and lets the fog pass (`All_To_Look`) also look with the player's objects in the air and top layers, which the original skips. Classic and CnCNet keep the once-a-second look. A cell is fully clear when its level reaches 0 and neighbours are clear; next to a hidden cell the lit cell's centre is clear by design (coverage exactly `c_lo`).

## 4. Not changed

Which cells are revealed, fogged or unexplored (`Mask_Visibility`, `ShroudFX_Note_Cell`), the ground-level (Z=0) convention, the map boundary rules, the one-cell apron ring (see the far apron below), the simulation, the options and INI keys (none added), tile uploads (same texture size, same 4 bytes per texel, same dirty set at the default feather).

### Far apron: the map edge fades into the cloud (b19, built, not run)

Superseded in part by "Map edge: no shroud, whole raised ground, short fade (b30)" below: the depth is now 1.5 cells (2 at most, not 8 to 11), the fade is drawn by the terrain shader and no longer by the shroud overlay, and observers and sessions without a shroud take it too. The rest of this section (which cells, the mirror, the mask read past the box) still holds.

Before: the apron was one ring of backdrop cells, and the border fade ended in a straight cut half a cell outside the outermost playable tips (`fs_shroud.sc` took `border = 1` past the edge box). On a map narrower than the view at 4K (most campaign maps) the margins on both sides showed terrain ending in a vertical cut with a sawtooth of half diamonds, then flat dark void. The user's screenshot of the deployed e6d14a11 build is that case. Scroll limits were never the cause: they already allow the view to reach the cut, and a map that fits the view is simply centred with empty margins.

Now, in the GPU world view (`GpuTerrain_World_View_Active`, soft shroud on), terrain is drawn past the edge for several cells and fades out:

- Which cells: `Far_Apron_Tile` (shroudfx.cpp, public as `ShroudFX_Far_Apron_Tile`). A cell qualifies when the height-aware `In_Local_Radar` says no, it is not raised ground that the flat test keeps, and its centre is within 1.35 x 8 + 1.5 = 12.3 cells (horizontal cell 48 px, vertical 24 px) of the border edge box. Below the bottom edge the test also accepts a cell whose tile, lifted by its height (12 px a level), comes back within that distance, so raised ground there leaves no undrawn hole in the fade. Where `In_Radar` says the map file has the cell (the strip between `LocalSize` and `Size`), that cell's own tile, height, brightness and water are drawn. Beyond it the map is folded back over its four edges in the diagonal axes u = x + y and v = x - y (`Mirror_Source`), so the terrain, its heights, its light and its water continue, and a hill at the edge becomes a ridge rather than a cliff. Cells whose index is negative or past the array are projected from their coordinates and never index `Map`.
- Drawing: `gputerrain.cpp` emits the same instances as for a playable tile (same water, ground-shading and material codes, taken from the source cell). Objects, overlays and smudges of the source cell are not drawn on the copy; the real strip cells draw as they are. The CPU view (`Tactical::Draw_Tiles`) is unchanged.
- Fade: `fs_shroud.sc` now computes a signed distance in cells to the edge box (negative outside, rounded at corners) and `border = 1 - smoothstep(-depth, borderWidth, sd)`. `depth` is `u_shApron.x` = 8 cells times a static two-octave value noise of the cell position (0.65 to 1.35), so the end is irregular, not a line. With depth 0 the formula is the old straight cut exactly. Outside the play box the shroud and fog coverage is read from the real mask (stage 1, `s_mask`) at the nearest point of the play box, so an unexplored or fogged edge carries on outward and a revealed one fades to the haze. The haze cloud under the fade is the existing one (the outer quads past the mask square already use the same shader and tile).
- Parameters: `u_shApron` (new, `x` depth in cells, `y` and `z` the real mask texels and cells per side); the shroud parameter block grew from 16 to 20 floats (`shroudfx.cpp`, `Backend_Set_Shroud_Params`, `video.h`). The depth is 0 whenever the world view is off, so the view-off present path and the CPU view show the old cut.
- Not changed: the radar, `Play_Area_World_Rect`, the mask contents and sizes, every simulation predicate. `ScrollClass::Resolve_Point` reports "not over the map" for the ground of far apron cells, as it does for the ring; an object on the map whose art reaches over them can still be picked (see "Edge targeting" below). The top scroll limit changed later, also under "Edge targeting".
- Side effects: the Border width option now sets only how far inside the edge the fade starts (it no longer darkens the edge itself; about 2 to 4 percent dimming remains at the scroll limit, 24 px past the tips). Anything drawn outside the map (aircraft or reinforcements arriving from beyond the edge, effects) is now visible faintly out to the fade depth instead of being cut at the edge.
- Cost (estimate): the loop already visited these cells; up to a few thousand extra terrain instances per frame on a small map at 4K (a 48 x 24 diamond each, under 0.1 ms) plus one `Far_Apron_Tile` test per visited cell (a few integer compares). Shader: two value noises and a four-tap mask read, only for pixels within the border width of the edge box or outside it; nothing for the interior. Memory: none.
- Limits: tiles are copied, not flipped, so a mirrored cliff or road piece faces the wrong way (it is faded into dark within a few cells); a map that is itself smaller than 8 cells in some direction folds more than once and repeats. The sawtooth of half diamonds along the edge inside the mask is covered by the same terrain. Never seen on screen.

### Map edge: no shroud, whole raised ground, short fade (b30, built, not run)

Three reports: an observer on a snow map with no fog saw a hard sawtooth cut and black beyond it, with the raised ground at the top edge stepping through structures; a campaign mission with the shroud on showed wide dim bands past the left and right edges ending in a straight vertical line; the fade was "excessive and leads to player confusion".

Causes (read from code):

- Observers. `ShroudFX_Begin_Shroud_Pass` set `_ReplaceEdges` false when `Session.ObiWan` was set, so for an observer `ShroudFX_Update` switched the overlay off, `view.ReplaceEdges` was false and `Far_Apron_Tile` was never asked. The map ended in the one-cell ring only: the hard sawtooth in the screenshot. Skirmish with the shroud off, the "I can see everything" cheat and revealed maps were not excluded; they already had the overlay.
- Clipped structures. The tile loop (gputerrain.cpp) and `Tactical::Draw_Tiles` draw a cell's ground only where the height-aware `In_Local_Radar(cell, true)` holds, which needs `x + y > W + 2 LY + height`. A raised cell on the top rows of the playable map (flat test true) fails it, because its lifted position crosses the top edge line. Its ground was not drawn (only the one-cell ring was), but objects are never culled by that test, so a building stood whole on ground that stopped in a staircase beside it, and the cliff faces cut off. The same test culled the overlays of those cells (`Tactical::Draw_Overlays`). With the overlay on, a second cut came from `fs_shroud.sc`: the edge fade was a screen-space multiply on every pixel past the edge box at the ground-level position, so a tall object or lifted ground above the top edge line was darkened or hidden like the ground beside it. There is no clip rectangle from the map's pixel bounds: nothing but the shroud overlay reads `Play_Area_World_Rect` for drawing.
- Fade size. `APRON_FADE_CELLS` was 8 (0.65 to 1.35 times, so 5 to 11 cells), drawn with a gentle smoothstep.

Changes:

- `shroudfx.cpp`: `_ReplaceEdges` no longer excludes `Session.ObiWan` (still excludes `Debug_Map`, frame-checksum runs, no overlay). The overlay haze is 0 when `No_Shroud_Session()` is true (observer, `CHEAT_SEE_EVERYTHING`, or no `IsShadowGrow` and either `!IsShroud` or `IsVisionary`), so with nothing to hide the edge fades into black, not the cloud. `ShroudFX_Raised_Top_Cell` and `ShroudFX_Edge_Fade_Params` are new.
- Depth: one constant, `APRON_FADE_CELLS = 1.5` (shroudfx.cpp), 0.65 to 1.35 times in the shader, so the terrain is gone within 2 cells (about 4 cells from the old 8). `APRON_REACH_CELLS` follows (2 + 1.5 cells).
- `fs_gputerrain.sc` fades the ground itself: `keep = 1 - smoothstep(0, depth * ragged, out_cells)`, rgb times `keep^2`, where `out_cells` is the rounded-corner distance in cells (48 x 24 pixels) outside the edge box. `keep` is 1 on the line with zero slope, so brightness is continuous across it; it is about 0.55 at a third of the depth and 0.07 at two thirds, so no detail is readable past about one cell. `ragged` is a static two-octave value noise of the position, which keeps the ragged end. The distance is measured at the pixel's flat position for the top edge (drawn position plus the tile's lift, 12 px a level, passed in the instance flags: `TERRAIN_FLAG_LIFT` 256 per level) and at the drawn position for the bottom edge, so raised ground of a cell inside the map is never faded at the top, and raised ground that is lifted into view at the bottom stays whole, as in the height-aware test. An extra image (cliff face) of a cell on the playable map (flag `TERRAIN_FLAG_OWNER_INSIDE` 128) is never faded. Left and right have no lift.
- `fs_shroud.sc`: with the far apron on (`u_shApron.x > 0`) the overlay draws no edge fade at the line, so objects and raised ground at the edge are not touched. At the sides and the bottom (since 2026-11-20 the top as well, see "Weather past the top edge") it closes the haze over the void where the ground's fade ends: `border = smoothstep(0.25 x depth, 1.35 x depth, distance)`, 0.4 to 2 cells past the box, so a shroud-on map narrower than the view still sits in the cloud (black with nothing hidden) and aircraft arriving from beyond the sides or the bottom stay hidden until they are about 2 cells from the edge. Without the far apron (world view off, CPU view) the old straight cut and the Border width fade are exactly as before.
- `fs_shroud.sc` (review): the coverage past the box and in the box's outer half cell is read on the line through the centres of the outermost playable cells (48 px in from the side box lines, 24 px from the top and bottom), no longer at the tips (24 and 12 px). At the tips the blur reaches the cells beyond the apron ring, which are always shrouded in the mask: about 0.25 coverage at the default feather and more at the user's 1.0, so the overlay dimmed every pixel past the tips by roughly a third to a half. That was the straight vertical line in the campaign screenshot (and the line where the dim band began); the b30 terrain fade alone left it in place. On the centre line the leak is about 0.01 at feather 0.5 and 0.09 at feather 1.0, both below the ramp start (0.10), so a revealed edge is not dimmed; wider feathers (the slider goes to 4) still leak a little.
- Raised top ground: `gputerrain.cpp` draws a cell that fails the height-aware test but passes the flat one (`ShroudFX_Raised_Top_Cell`) as its own tile, at its lifted position, whole; `Tactical::Draw_Overlays` draws its overlays (both only in the GPU world view with the soft overlay on; the review added that condition to the overlays, which had drawn over missing ground in a checksummed run). `Resolve_Point` is unchanged: the ground there is still pickable (they are not "apron"), and objects there were always pickable. The shroud mask already shows such a cell as revealed as the first mappable cell down the diagonal.

Not changed: scroll limits (the b20 top extension stays), the radar, the mask contents, the b20 picking rule (an object shown past the edge stays clickable, the ground past it is not), every simulation reader, the classic CPU view.

Correction from the review, on the clipped structures in the observer screenshot: the step was not the culled tiles. Culling alone cannot make one, because the first row the height-aware test keeps is lifted exactly onto the flat top line. It came from the classic shroud, which observers still used: `Tactical::Cell_Shadow` returns -2 (solid black) for every cell outside the height-aware rectangle, and that black diamond is drawn at the cell's ground-level (Z=0) position into the light buffer, which multiplies terrain and sprites alike. For a plateau of height h on the top rows, the h never-mappable rows put black over the lifted ground of the next h rows and over the buildings standing there: an edge 12 h px lower than over flat ground (about 60 px at 4K in the screenshot, height about 5), cutting through structures. The b30 change removes it for observers by putting them on the soft overlay, which draws no Z=0 shapes. The culled raised tiles above the line were a separate, smaller gap, which the raised-top drawing fills. Where the overlay is off (checksummed runs, no overlay) the old cut remains.

Limits: the Border width option (default 0.5 cell, the user's file 0.2) now only matters in the classic path; in the GPU world view the fade starts at the edge line, so brightness is 1 up to it. Objects that stand past the top edge are no longer dimmed; past the sides and the bottom they are hidden from about 2 cells out. With the shroud on and a revealed top edge, the strip above the top line (at most about 2.5 cells, the b20 scroll extension) ends in black, not cloud, where the ground's fade is over. Water mist, lights and weather drawn before the overlay can still show over the black within that distance. The terrain light and weather passes still run over the faded ground, so a light near the edge can show on it. Mirrored terrain is not flipped (as before); within 2 cells it is faint. A hill at the bottom edge keeps the old reach rule. Observers now run `ShroudFX_Update`; their mask is all revealed, so the only change is the edge. Never seen on screen.

### Top edge after the bug pass (2026-11-19, R5; built, not run)

Report: the upper corners draw wrongly, and edges still have faults (screenshots: a dimmed band over everything above the top line with a darker rectangle in the corner; black diamonds and lit raised ground high above the line).

- Lifted apron ground. `fs_gputerrain.sc` measured the top fade at the flat position (drawn position plus the lift) for every tile, including far apron tiles copied from raised cells. A mirrored plateau past the top edge was therefore faded as if it lay near the line, and drew bright terrain up to two or three cells above it, beside apron cells that had already faded to black: the black diamonds in the screenshot. The flat measure now applies only to tiles whose cell is on the playable map (flag 128); apron tiles fade where they are drawn. Raised ground that belongs to a playable cell is unchanged.
- The dimmed band (about 0.35 of full brightness over ground, cliffs and the waterfall alike, past the top line and past the left line, nearly black where both apply) is not explained yet. Ruled out: the ground fade (it reaches black within two cells and is not uniform), the cell light field and ambient darkening (they cover the strip cells as any other), the light buffer (cleared neutral, no shroud shapes with the soft overlay), the cloud overlay (whole view), the sprite and terrain sun shading. Left: the soft overlay's coverage past the box at the user's feather of 1.0 (the clamped read on the outermost cells' centre line). `ShroudFX_Update` now logs `[SHROUD_EDGE]` every 900 frames: the apron depth, feather, ramp start, whether the session hides anything, fog of war, and the mask's shroud and fog coverage (0 to 255) at the top, left and top-left corner read points. Coverage above the ramp start there settles it on the overlay; zero coverage rules the overlay out.

### Straight top edge (2026-11-20, q20-display; built, not run)

Report: the top of the play area shows a zigzag saw edge with a dim band under it, on several maps.

- The dim band was the soft overlay. The `[SHROUD_EDGE]` lines from the 2026-11-19 sessions with nothing hidden read a shroud coverage of 65 of 255 at the top read point (left 23, corner 87 to 123), above the ramp start of 0.104 x 255 at the user's feather of 1.0. Mask cells past the apron ring were always fully shrouded, and the blur (radius two cells at that feather) carried them onto the line through the outermost cells' centres, which the shader reads for everything past the box. Now every mask cell outside the play area and its apron copies the nearest cell inside them (`Build_Outer_Sources`, a breadth-first spread outward at each resync; `Note_One` updates the copies with their source). A revealed edge reads zero coverage past the box and is not dimmed; an unexplored edge stays dark.
- The saw edge was raised ground of the top rows. Cells the height-aware test drops from the top of the map are drawn whole, lifted past the line, and were faded at their flat position (as playable ground), so their diamond tips and cliff faces stood bright above the line against apron ground already faded to black. `fs_gputerrain.sc` now fades the top edge at the drawn position for every tile, extra images included, starting on the straight line of the edge box and reaching black over the fade depth (1.5 cells, no ragged variation at the top). The sides and the bottom keep their ragged fade and still leave extra images of playable cells alone.
- Limit: objects standing on those raised top cells (trees, buildings) are not faded and can stand over the black above the line, as before. Never seen on screen.

### Weather past the top edge (2026-11-20, x21-offmap-shroud; built, not run)

Report (screenshot `_triage/intake-2026-11-19/offmap_weather_shroud.png`): a wide band above the top line shows a streaky brown cloud while the unexplored shroud elsewhere is near black.

- The band is the dust storm's sandy veil (`Submit_Cloud_Overlay`, alpha blend toward 0.80 / 0.66 / 0.46 through the drifting dust texture; the band's pixels sit at that ratio, about 14 to 42 of 255). It is the only weather term that lifts black: the grade, the cloud shadows and the dust cast multiply and leave black black. The atmosphere fog, the ion storm flash and the rain and sand particles also add light and would show the same way. All are drawn before the soft overlay, and the overlay closed the void at the sides and the bottom but not at the top, so over a revealed top edge every additive weather term reached the top of the view.
- `fs_shroud.sc` now closes the void on all four sides with the same term: `border = smoothstep(0.25 x depth, 1.35 x depth, distance past the box)`, 0.4 to 2 cells out. Past that the view is the shroud's cloud (black with nothing hidden) whatever the weather and at any scroll position. Within the first 2 cells above the line the ground fades out as before and weather can still show faintly over it.
- Limit: tall art of the top rows more than about 2 cells above the line is now covered by the cloud, as it already was past the sides and the bottom.
- The shroud cloud itself is unchanged since before 69e6cc12 (`fs_shroud.sc`, the mask, the haze tint and its uniforms are the same; the Developer scales are 1 with Developer mode off, and the overlay is still drawn after every weather pass). It reads as flat black because `[Video] ShroudHaze` in the user's SUN.INI is now 0.15 (it was 0.5 on 2026-11-15): the cloud then spans about 2 to 14 of 255, which matches the screenshot's unexplored pixels (6 / 7 / 9 to 9 / 10 / 12). Shroud haze 0.50 on the Video page brings back the earlier look (about 8 to 46 of 255); the default is 1.0. A mouse wheel turned over that row also changes it in steps of 0.05.

### Left and right sides (2026-11-20, e22-side-edges; built, not run)

Report: "Left and right play area sides I think might be showing a bit further out than intended."

Limits measured from the outer tips of the outermost playable cells (`Play_Area_World_Rect`), world pixels (1:1 at native 4K; observer zoom level n multiplies them by n on screen):

| Edge | Original game | Before (GPU / CPU view) | Now (GPU / CPU view) |
|---|---|---|---|
| Left, right | 0 | 24 / 24 (half a cell) | 0 / 0 |
| Top | 72 (6 half-rows) | 72 / 12 | unchanged |
| Bottom | 0 | 12 / 12 (half a row) | unchanged |

- Scroll limit. `Tactical_Position_Limits` widened the play rectangle by `ShroudFX_Border_Pixels` (24 px a side) so the view could reach the apron ring's straight edge. At the left or right limit the screen edge therefore showed a 24 px strip of apron ground at full brightness outside the tips, on top of the sawtooth notches between the tips that the original also shows. The sides now stop on the tips, as in the original (`xmin`/`xmax` in the reconstructed `Clamp_To_Tactical_Rect`). The notches stay filled by the apron ring. Top and bottom are unchanged; the bottom still reaches half a row past the original.
- Maps narrower than the view (most campaign maps at 4K, for example GDI1A at 44 cells, 2112 px). The view is centred and the margins show the far apron. Its ground fade and the haze closure were measured in 48 px cells sideways and 24 px cells vertically, so the sides ran twice as many pixels out as the top: ground to 71 to 121 px past the tips, the haze closing from 42 to 121 px. Both are now measured in 24 px steps on both axes (`fs_gputerrain.sc` side and bottom fade, `fs_shroud.sc` `far_cells`): ground is gone 47 to 73 px past the side tips (the top: 48 px), and the haze closes from 33 to 73 px past them (the top: 21 to 61 px). The bottom and the corners use the same measure, so they are unchanged except at the corners, which are now round in pixels.
- Objects past the sides (an arrival from off the map, a unit kept by the edge rule of "Units at the map edge") fade under the haze over 40 px rather than 79 px. It is a smoothstep, not a cut, and nothing on the playable cells is touched: the closure starts 33 px past the tips, outside a unit standing on the outermost cell. The edge gate of 0.2.19 is unchanged.
- Simulation: none. The scroll limits are the local player's view state; nothing synced reads them. All rulesets get the side limit; it matches the original.

### Shadow frames stay renderer-independent (batch 2, built, not run)

`Tactical::Cell_Shadow` no longer reads `ShroudFX_Replaces_Edges()`. It used to return 0 instead of -2 (all black) for an explored cell with no explored neighbour while the soft shroud was active, and that value was stored in the saved `CellClass::ShadowFrame` / `FogFrame` by `DisplayClass::Map_Cell` and its neighbour updates. The stored frames now match the classic renderer. No draw path needed the remap: with the soft shroud active, `CellClass::Draw_Shroud_And_Fog` and the GPU terrain shroud pass draw no SHROUD.SHP or FOG.SHP shapes, and the overlay mask reads only the visibility flags. The one effect of the remap that changed flags, in `DisplayClass::Fog_Cell` (an explored neighbour left isolated when fog regrows has `IsFogVisible` cleared without the classic cascade), is now written out explicitly in that branch.

Still open: `Sync_Mapped_Layer_Neighbors` and `DisplayClass::Fog_Cell` choose between the classic cascade and the soft-shroud branch with `ShroudFX_Replaces_Edges()`, so the cell visibility flags can still differ between a peer with the overlay and one without.

### Apparent shroud lookup is for drawing only (batch 2, built, not run)

Near the top of the map a cell on raised ground is never mapped, because the reveal code (`Sight_From`, `Map_Cell`) uses the height-aware `In_Local_Radar`, yet raised terrain from further down the map is drawn over that spot. The soft shroud (`Mask_Visibility`) shows such a cell as revealed as the first mappable cell down the diagonal, up to 16 steps. Batch 1 made `MapClass::Is_Shrouded` / `Is_Fogged` answer the same way, which also changed what aircraft, move orders, building placement and locomotors saw near the top edge.

Now there are two lookups:

- `MapClass::Is_Shrouded` / `Is_Fogged` are the simulation's answer again: each reads the flags of the cell the coordinate appears over (second step `Adjacent_Cell(FACING_SE)`), the same code as before batch 1. Every caller not listed below uses them, including aircraft (fire, sight, `Can_Enter_Cell`), foot move orders and `What_Action`, unit `What_Action`, jumpjet, fly and tunnel locomotors, `TechnoClass::Fire_At`, `Find_Nearby_Shroud`, building placement legality (`Passes_Shroud_Check`) and its cursor (`Draw_Placement_Cursor`, kept with the legality it shows), `CellClass::Is_Shrouded` / `Is_Fogged`. The exception is `FootClass::What_Action(ObjectClass const *)`, which uses the apparent lookup since b20 (see "Edge targeting").
- `MapClass::Is_Shrouded_Apparent` / `Is_Fogged_Apparent` use the stand-in rule (`code/shroudproxy.h`, `ShroudProxy::Stand_In` and `Is_Hidden`). They are for drawing and the local interface only: tactical.cpp, battleoverlay.cpp, buildgrid.cpp, rangering.cpp, radar.cpp, scroll.cpp (cursor action), ambience.cpp, shaderfx.cpp, spritefx.cpp, ion.cpp weather masks and dust emitters, the `Draw_It` gates in aircraft, bullet, blight, laser, ovrlight, particle, vanim and wave, the building draw helpers and `Is_Radar_Visible` (building and techno), `TechnoClass::Is_Decoration_Visible` and the optical camouflage draw.

Both return false under `Debug_Map` or `Session.ObiWan`. They differ only for raised cells outside the height-aware rectangle; `tests/shroudproxy` checks that on a synthetic map.

### Edge targeting (b20, built, not run)

User report: on GDI mission one the Hand of Nod could not be targeted. GDI1A has `Size=0,0,48,63`, `LocalSize=2,10,44,47` and the Hand (`NAHAND`, 3x2) at cell 51,27 on a level-6 plateau. Its centre (52,28) appears over cell (49,25), and `Is_Shrouded` reads that cell's flag. With x + y = 74 and height 6, (49,25) fails the height-aware `In_Local_Radar` (74 > 48 + 20 + 6 is false), so the reveal gates added in 50624b5b (`Sight_From`, `Map_Cell`) never map it. The reconstructed original had no such gate (`Sight_From` used `In_Radar`), so the original mapped it. `FootClass::What_Action(ObjectClass const *)` therefore turned the attack into MOVE for ground units (`MoveToShroud` defaults to yes) or NOMOVE (campaign only, `Session.Type == GAME_NORMAL`), while the drawing, which uses the apparent lookup, showed the Hand as revealed. Batch 1 (9121f727) did not show the fault, because `Is_Shrouded` itself used the stand-in rule there; the batch 2 split described above (e6d14a11) put `Is_Shrouded` back on the raw flags and exposed it.

Changes:

- `FootClass::What_Action(ObjectClass const *)` tests `Is_Shrouded_Apparent`, the rule the player sees and that `Resolve_Point` already uses. The two lookups differ only on those never-mapped raised top cells, and the apparent answer is never more restrictive, so this only lets the player attack what is drawn there. It runs only in campaign. Beside the cursor and click, `Execute_Waypoint_Path` reads it too: it reads the same map flags, heights and local rectangle as `Is_Shrouded`, with no options or render state, so it stays deterministic. Classification: fixed (the original allowed the attack).
- `ScrollClass::Resolve_Point`: the apron ring and far apron no longer return before object picking. Over the apron, `Get_Selectable_Object` runs, and its result is kept only when the object's centre is inside the play area (the flat local rectangle, or the height-aware one, which adds raised ground below the bottom edge) and the object is drawn there (not hidden, invisible, or under apparent shroud or fog). Otherwise the point is still "not over the map". Picking itself is unchanged: an object is found within about 14 x 20 px of its position pixel or through the footprint cell under the pointer, so the art of a tall building above its footprint is not a pick area, as in the original. Local input only.
- `ScrollClass::Scroll_AI`: while the pointer is inside the tactical view and `Resolve_Point` reports no map under it (apron ground, or the margin past a map smaller than the view), the cursor is set to the plain pointer. Before, the last action cursor stayed up there, so an attack cursor could show over the apron strip beside a target while the click was dropped. Local input only.
- `Tactical::Tactical_Position_Limits`: while the GPU world view is active, the top limit is six half-rows (72 px) past the top tips, as in the original game, instead of 12 px, so raised ground and tall buildings on the top rows can be scrolled into view. The far apron fills the strip. A map that fits the view keeps its centred framing. The CPU view keeps the 12 px limit. Local presentation only.

Not changed: the reveal gates in `Sight_From` / `Map_Cell`, so `IsMapped` on those top cells still never gets set, and every other simulation reader (move orders through `What_Action(Cell)`, aircraft, `IsDiscoveredByPlayer`, auto-targeting through `Evaluate_Object`) still treats them as shrouded. A move order onto a raised top cell that looks revealed still gives the shroud action.

Still open after the b20 review:

- Raised ground within height / 2 cells of the top edge keeps a raw shroud flag that can never clear. In every game type `Passes_Shroud_Check` refuses buildings there, force-fire on the ground becomes a move (`FootClass::What_Action(Cell const &)`), and aircraft (`MoveToShroud=no`) get the no-move cursor; in campaign `AircraftClass::Can_Enter_Cell` also refuses those cells. The fix is the reveal gate (flat test in `Sight_From` / `Map_Cell` and their companions), which changes saved shroud state.
- A left or right press over apron ground is dropped (`ScrollClass::Message_Handler` requires `Resolve_Point` to succeed), so a band box cannot start there and a right click there neither deselects nor cancels a mode. The ring was one cell deep; the far apron makes the band about 12 cells deep in the GPU world view.
- The 72 px top limit is gated on the GPU world view, not on the far apron being drawn. Where the soft shroud overlay is off (a checksummed verification run, or the overlay cannot be created) the strip shows the classic black. Observers no longer belong to that list (b30).

### Units at the map edge (2026-11-20, R4; built, not run)

User report: "Units runing along edge of map can clip in and out briefly." The `[EDGE_OBJECTS]` lines in the 2026-11-19 logs settle it. On G_CANYON (`LocalSize=4,4,118,114`, shroud off) every edge object in two windows was held back by the shroud gate and none was drawn (`drawn=0 shroud_gate=77 first=89,49`, `drawn=0 shroud_gate=25 first=89,50`); on DUEL with the shroud off, 21 of 61 were held back (`first=92,6`). The G_CANYON cells lie inside the top line (x + y = 138 against 133), so they are raised ground near the top (height not read from the map file). The DUEL cell 92,6 is one cell past the right side (x - y = 86 against a limit of 84), and other windows name cells past the left side (DUEL 49,136) and the bottom (G_CANYON 162,213, `shroud_gate=44`): the gate fired on every side, not only the top. The fog gate never fired (no fog in those games) and `hidden` was always 0.

Cause: `Tactical::Draw_Objects` hides a mobile object that is not allied when `Is_Shrouded_Apparent` says its position is shrouded. That lookup moves up the diagonal by half the object's height in levels (an odd level reads two cells). Near the top line that lands on a cell outside the flat local rectangle, which the stand-in rule leaves standing for itself, and which is never mapped (the reveal gates use the height-aware rectangle; `Reveal_The_Map` clears such cells even in a no-shroud game). The same holds for an object standing on any cell past the height-aware rectangle. As an enemy unit crosses slopes its height changes level by level, so the lookup flips between a mapped and a never-mapped cell and the unit blinks. Own and allied units skip that gate, so only enemy and neutral units blink.

Change (`code/tactical.cpp`, new `Mobile_Gate_Hidden`, used by the fog and shroud gates of the mobile-object branch): when the apparent lookup says hidden, the object stands on a mappable cell and its lifted lookup cell is inside the flat rectangle, it stays hidden as before. Otherwise it takes the flags of its own cell if that is mappable, or of the nearest mappable cell found by stepping up to 16 cells in the eight directions. With the shroud off every mappable cell is mapped, so nothing is gated at the edge; under shroud or fog the unit shows exactly when the ground beside it is revealed. Drawing only: the simulation lookups, the radar, picking and the other draw gates are unchanged. The CPU view takes the same rule, since it shares `Draw_Objects`.

`[EDGE_OBJECTS]` gains `kept_by_edge_rule=`: how many of the drawn edge objects the new rule let through the shroud gate (counted when the object stands past the height-aware rectangle; the fog gate is not counted). The search checks cell coordinates against the 512 by 512 array before `Map.Is_Valid`, which does not. The player's own and allied units never took the shroud gate, so if those are the ones that clip the cause is not this one: the log would then show them under `drawn` with `kept_by_edge_rule=0`. A nonzero `shroud_gate` with the shroud off would now mean the cause is elsewhere.

## 5. GUI

Draw order read from bgfxbackend.cpp:

- GPU world view: lights, then the shroud (`Submit_Shroud_Overlay` inside `Submit_World_Interface`), then the interface sprite layer (health bars, pips, brackets, talk bubbles), the GPU overlay primitives, then the keyed CPU overlay set (text, messages, tooltips, markers, rubber band). Everything the player reads from the interface is drawn after the shroud, so none of it is multiplied. The shroud quad is also cut by the overlay exclusion scissors (sidebar, dialogs).
- View-off path: shroud, then `GpuPost_Submit_Ui_Restore` puts back every pixel an interface scope changed. Messages (msglist.cpp:1221) and the tooltip (cctooltip.cpp:185) open scopes, so they are restored over the shroud; the plan's open item is closed for them. Pixels a scope draws that equal what was under them are not in the mask (only changed pixels are), so a glyph pixel that happens to match the battlefield would show shrouded; this is the old behaviour, unchanged, and only on the fallback path.
- The shader reads only the mask and writes a transmission; it samples no frame or interface texture.

## 6. Cost (estimate, not measured)

At 3840x2160 the overlay covers about 7 to 8 million pixels of tactical view. Old: one bilinear fetch per pixel. New: four bilinear fetches of a 1 MB mask (cache-resident) and about 60 ALU operations, with an early discard where there is nothing to draw (saves the blend write over visible ground). Estimate +0.1 to 0.3 ms GPU per frame. CPU rebuild per texel is about the same (a weighted sum instead of a max, no border maths). Uploads: no increase at the default feather; sliders above 0.5 cell now rebuild and upload a larger neighbourhood (see table).

## 7. Verified by reading versus only on screen

Read and measured on the model: shader and C++ consistent, build and shader compile, draw order and GUI findings, leak and contour figures, timings. Only on screen: whether the edge looks organic and soft at 4K, whether lone lit cells darkening is noticeable, whether the dither removes banding on dark terrain (and the half-level lift over fog), whether the drift is invisible enough, and the real GPU cost.

## ground-1203: diagnosis log and haze clip

Owner screenshot (observer, GPU view, 26.11.8 era): hard sawtooth along the top edge, soft green and blue clouds above Tiberium fields in the black. The edge overlay in the shader (apron ring, ground fade, haze closing the void 2 cells past the box) would hide both, so the picture is one where the ring and the closing were not active or not drawn. The owner's log of the session (`Debug/DEBUG_27-11-2026_01-18-00.LOG`, 26.11.8, Direct3D 12, `GpuTerrain=1 GpuWorld=1/1`) has `[SHROUD_EDGE] apron=1.50` for its first scenario (so the overlay and apron ran there) but no line at all for the three scenarios after it, and it ends at 01:22:33 with a new game starting, so the observer game of the screenshot (01:25) is not in it. The missing lines were a logging bug: the 900 frame counter was never reset for a new scenario, so a session logged only once it ran longer than the one before.

Changes: (1) `[EDGE_STATE]` line, one per session and then every 1800 frames, written also when the soft edge is off: soft edge on or off, overlay available, observer, no-shroud, world view, border, apron depth, play box, edge clip in view pixels, view rect, scroll. (2) `[SHROUD_EDGE]` resets with the frame counter. (3) `Update_Border_Metrics` runs every update, not only on a shroud resync. (4) The Tiberium haze and glow resolve (`GpuPost_Submit` pieces) is cut by `Clip_Pieces_To_Map` like the lights and particles. The root cause of the picture is not proven; the next screenshot plus its `[EDGE_STATE]` line settles which condition was false.

## Soft edge over the map margin (2026-12-03, edge-1270; built, run in the bench)

Replaces the straight cut, the black mask pass (`fs_mapmask.sc`, removed) and the 48 x 24 px fade to black of 26.11.27.

- `MapBounds::Soft_Edge` (`code/mapbounds.h`) gives two boxes in absolute world pixels. Inner: the playable tips at the sides and
  bottom, 36 px above them at the top (`TOP_CLEAR`). Outer: 72 px further out at the sides (`FEATHER_X`), 36 px at the top and
  bottom (`FEATHER_Y`), never past the line whole map cells fill (`Edge_Box` of `Map_Area`), and never with less than half a cell
  of fade (the fade moves in on maps with a thin margin).
- The GPU world view draws every map cell (`In_Radar`), not only `In_Local_Radar` ones (`gputerrain.cpp` `_SoftEdge`). Ground is
  clipped at Outer (`ShroudFX_Map_Clip_Params`); lights, glows, haze and particles are clipped at Outer (`Edge_Box_Screen_Rect`).
- `fs_shroud.sc` no longer discards outside the map: it draws shroud and cloud over the whole view, with a border term that
  rises from Inner to Outer (smoothstep, round corners). Past the line through the outermost playable cell centres the
  explored and fog state is read on that line, so it carries straight outward.
- Camera: `Tactical::Camera_World_Rect` = Outer; `MapBounds::Camera_Limits` keeps the view in it and centres it on an axis the
  box does not fill, with no jump where the view grows past the box.
- Bottom: ground standing high at the foot of the map is drawn lifted and the map has no cells for the room below it.
  `shroudfx.cpp` `Refresh_Ground_End` reads where each cell column's ground ends, `MapBounds::Even_Ground_End` turns steps into
  slopes, and the mask's alpha channel carries the per-column ramp (`Bottom_Ramp`), so the shroud is complete where the ground ends.
- `[EDGE_STATE]` now logs `soft_edge`, `soft_inner`, `soft_outer`, `bottom_reach` and how many columns end short of Outer and of
  the playable tips.
- The view's first cell is found with `MapBounds::Cell_Of` (floor): `Coord::As_Cell` rounds towards 0 left of and above cell 0,
  which dropped the leftmost cell column when a map smaller than the view was shown.
- Without the shroud overlay or the GPU world view (`ShroudFX_Soft_Edge` false) the old limits and `Edge_Box` clip remain.
- Cost, TIERS revealed at far zoom, 3840x2160, one run each way: GPU 3.3 to 3.5 ms before, 3.5 to 3.9 ms after; 128 fps both.

## Edge at the playable boundary, border slider (wave 1400, branch edge-1270)

- Owner report: on CASEYCAN (Size 0,0,128,102, LocalSize 6,7,118,89) the view ran 72 px past the playable tips and the railway
  ended in a blunt stub in that margin. The Options "Map border fade" slider (`ShroudBorderWidth`) did nothing to this edge:
  `_BorderCells` only fed the old CPU border and the shader's apron read distance, while `Soft_Edge` used the fixed
  `FEATHER_X`/`FEATHER_Y` and `TOP_CLEAR`.
- `MapBounds::Soft_Edge(play, map, feather_x, feather_y, bottom_reach)`: Outer is now `Edge_Box(play)`, the line through the centres of
  the outermost playable cells (24 px inside the tips at the sides, 12 px at the top and bottom), clamped to whole map cells and to
  the ground end at the bottom as before. Nothing outside the playable area lies inside it, so no margin ground shows in the valleys
  of the cell sawtooth. Inner lies the feather further in; the feather never takes more than half the box. `SoftEdge` carries
  `FeatherX`/`FeatherY`, which `Bottom_Ramp` and `_RampTop` use. `FEATHER_X`, `FEATHER_Y` and `TOP_CLEAR` are gone; the top no longer
  lets the view run above the first row (tall art on the first playable row now sits in the feather and its top is cut by the view).
- Feather = `MapBounds::Border_Feather_Cells(ShroudBorderWidth)` = 1 + width, held to 1 .. 6 cells; 48 px a cell at the sides, 24 px at
  the top and bottom. The default 0.5 keeps the 1.5 cells of before. The camera box (Outer) does not change with the slider.
- `ShroudFeatherWidth` (in-map shroud softness) and `ShroudHaze` (cloud strength, also over the edge) were already wired; checked at
  runtime. Pictures and numbers: `_triage/shots-fixes-1400/edge-1270/index.md`.

## Top edge over raised ground and cliff art (wave 1400 follow-up, branch edge-1270)

- Review of 82a0be55: with `TOP_CLEAR` gone, the top stopped on the flat centre line of the first playable row, and raised ground and
  cliff faces on the first rows (drawn lifted up the screen) sat above it under full shroud (CLIFFSIN, shot 08).
- The mirror of the bottom treatment. `MapBounds::Top_Art_Line` walks the first 32 rows of playable cells (flat `In_Local_Radar`,
  the cells gputerrain draws whole) and, per cell column x - y, lifts the line to each cell's lifted centre
  (`CellClass::Render_Rise`: levels plus the cliff art above the tile), half a row lower in the two neighbour columns. `Even_Line`
  (reach 2) smooths it without ever putting it below what a column needs. The map margin above a lifted cell lies higher still, so it
  stays under the shroud.
- `Soft_Edge(..., bottom_reach, top_reach)`: Outer's top (camera stop, light/glow/particle clips) rises to the highest column, never past
  the map's own whole cells. `Top_Ramp` closes every other column on its own line over the whole feather; the mask's alpha is now the
  larger of the top and bottom ramps (`Top_Ramp_At`, `Bottom_Ramp_At`), so `fs_shroud.sc` is unchanged. A changed top line resyncs the mask.
- Read in `Refresh_Ground_End` (game thread) on a new map or view rectangle, on a forced read (resync) and otherwise every 30 game frames:
  cell heights and tiles change rarely. `[EDGE_STATE]` logs `top_reach`, and `top_lifted` (columns lifted above the flat line).
- Pictures: `_triage/shots-fixes-1400/edge-1270/index.md`, rows 14-17.
