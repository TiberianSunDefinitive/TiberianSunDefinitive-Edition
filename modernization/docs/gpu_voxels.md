# GPU voxels (2026-11-15)

Status, 2026-11-16: single-render jobs (turret-less vehicles, aircraft bodies) run in game; the
logs of 2026-11-15 and 16 show `[GPUVOXEL]` jobs drawn with `failed=0 unplaced=0` in all but one
early session. Turreted vehicles had never used this path up to then: the compositor check
failed on the stock palette (section 4). The check was relaxed on 2026-11-16 (built, not yet
run), so the hull + turret + barrel composition described below is reviewed by reading but has
not been seen in game. The text below is the design record of
2026-11-15, written before anything ran.

Request: "Move voxel rendering to GPU if it was not already." GPU world view, true-colour frames
only. View off, compare and parity frames: unchanged (nothing new runs). Nothing was launched or
seen; every look statement is by reading. Tags: [V] read in the code, [B] built, [E] estimate,
[A] assumption.

Build ERRORS:0; shaders 90 outputs with --Werror (12 new: four compute shaders x three
profiles); ctest 18/19 (netpacket fails as before, from another session). The voxeldraw test
target did not compile before this round (a `std::min` under `windows.h` macros in voxlib.cpp,
from an earlier session); fixed with parentheses, it builds and passes with unchanged goldens.

## 1. What was there

Per vehicle per frame the CPU walked every voxel of every section into a 256 x 256 byte buffer
(voxlib.cpp `Draw_Voxel_*_Normals_Lighting`), closed pinholes, and either cached the image
(hulls, keyed by pose) or composed it with turret and barrel on an 8-bit surface (turreted
vehicles, every frame: turrets and barrels are never cached). In the GPU view each image also got
a true-colour twin (a second walk writing colour, continuous shade and view normal) that was
uploaded to the 64 MB voxel page and drawn by the sprite pass (true_32bit_colour.md 2.1).

## 2. What it is now

GPU voxels replace the CPU raster and the cache for vehicles (`Unit_Draw_Voxel`: hull, turret,
barrel, the APC's water model) and aircraft bodies (`AircraftClass::Draw_It`), whenever the draw
is eligible (section 6). The rest of the pipeline is untouched: the image lands on the voxel page
in exactly the twin's encoding and is drawn by the same sprite record kind, so colour table slot,
house remap, light band, depth stepping, blend, per-object light, direction-aware gain,
weathering and the hidden-object outline all apply as before.

Per frame:

1. Record time (CPU, no voxel touched). `TechnoClass::Draw_Voxel` inside an open job runs the same
   `Precalculate_Light` / `Prep_For_Object` calls as `Techno_Render_Voxel_Object` (same matrices:
   facing incl. smooth facing, slope tilt, turret rotation and offset, recoil, barrel pitch, HVA
   frame, aircraft attitude), then `VoxelDrawSystem::Render_Gpu`, a copy of `Render` without the
   walk: same exchange sort of sections, same centre and region, and per section
   `Prepare_Gpu_Section`, a copy of `Render_Object` up to the drawer call: the same corner
   choice, the same rounding of the 8.8 steps, the same per-section `Precalculate_Normal_Lookup`
   (with the same side effects on the shared tables), the same view normal codes, then per normal
   index the texel bytes the twin would carry (row, shade scale after the plane's staleness guard,
   normal code). The record of the blit the CPU would make is made from the job
   (`GpuSprite_Record_Gpu_Voxel_Rle` for a cached pose, `..._Blit` for an uncached draw and for
   the turret composite), with the CPU's own clip, rectangles, depth, blend and light.
2. Bake: each finished job's image gets a place in the last quadrant of the voxel page (2048 x
   2048, kept for GPU voxels; twins use the other three).
3. Submit, compute, in the object view before its draws (bgfx sorts a view's compute first):
   - `cs_voxkey`, one dispatch per section in view (all its instances): every voxel finds its two
     buffer pixels with the drawer's own integer sums and puts its walk key there with an atomic
     max (section rank, column in walk order, place in the column; the largest key is the CPU's
     last write).
   - `cs_voxtexel`, same dispatches: the winner writes its texel (0 where the shaded VPL index is
     0, as the CPU's transparent byte).
   - `cs_voxfill`, one dispatch: per job pixel, per render in composition order, the pinhole fill
     with the CPU's bounds, then laid over the previous renders where not transparent; the result
     is stored on the page.
   - `cs_voxclear`: the scratch areas used go back to zero.
   Between dependent passes the scratch buffers switch between read and read-write access, which
   makes bgfx put a resource transition (a barrier) between them [V renderer_d3d12.cpp compute
   bind path].

### Primitive

Neither cubes nor billboards: the CPU look is a set of two-pixel splats at 8.8 fixed-point
positions in walk order, with single-pixel holes closed afterwards. Instanced cubes or sized
quads would change silhouettes and edges (and would need anti-holes logic of their own). The
compute passes reproduce the splats exactly, so the picture is the CPU's by construction.

## 3. How the match was established, step by step [V, by reading; never compared on screen]

| step | CPU | GPU |
|---|---|---|
| matrices | `Techno_Render_Voxel_Object` prep | the same calls, same order, same arguments |
| section order | exchange sort by MaxBounds.Z in `Render` | the same sort (copied), rank = draw order |
| corners, steps | `Render_Object`: corner by orientation, `lround(x*256)` to unsigned short | copied line for line |
| walk | y rows, x columns (direction by orientation), z runs forward or backward | per voxel: column (tx, ty) from the orientation's flips, z offset from the forward or backward parse decoded at upload (both parses run and checked to agree, else the section is refused) |
| position | 16-bit wrapping sums of T0 + tx T1 + ty T2 + z T3 | the same sums in 32-bit unsigned, masked to 16 bits (all terms < 2^26) |
| pixels | `(x >> 8) or (y & 0xFF00)` and the next byte (row wrap at x = 255) | same index arithmetic, same wrap, nothing past 65535 |
| overdraw | last write wins | largest walk key wins (key unique per voxel, 20 bits of walk + 4 of rank) |
| shading | `VPL[row][colour]` with row from the per-section table | row, continuous shade, normal from the same tables; VPL index 0 gives transparency |
| true colour | twin = colour index, shade scale, normal (plane walk, same pixels) | the same texel bytes |
| pinhole fill | in place, rows y0..y1, columns x0..x1, four neighbours, take above | all pixels at once; a fill can never depend on another fill (a hole's neighbours are non-zero by definition), so the result is the same |
| composition | body, then barrel/turret/barrel in the unit's order, transparent skipped, clipped to the compose surface | renders in the order added, transparent skipped, image clipped to the compose surface |
| blit | RLE_Blit / Blit_Block / Bit_Blit record | the same record makers with the image from the page |

The sun shadow is still the CPU's cached shadow image (unchanged code path), so its shape is the
same.

## 4. What can differ

- Turreted vehicles depend on EightBitDrawer's translation mapping no non-zero index to 0
  (`Gpu_Compose_Keeps_Coverage`, unit.cpp); if one does, turreted vehicles stay on the CPU path
  and the log says so. Until 2026-11-16 the check required the identity
  (`Gpu_Compose_Is_Identity`), which never holds with the stock data: the drawer matches `TEMPERAT.PAL` onto
  itself by closest colour, first index winning, and that palette holds 42 identical magenta
  entries (4 to 6, 204 to 207, 220 to 254), which all map to 3, while 255 maps to 96. No
  non-zero index maps to 0, so the translation moves colours on the 8-bit surface but never
  changes which pixels are covered, and the true-colour image keeps each voxel's own index.
  Where the CPU's true-colour twin had no kept value for a pixel it showed the moved index (3
  or 96) at unit shade; the GPU job shows the voxel's own colour there.
- A voxel whose colour index is 0 (invalid art) is drawn at its VPL index at unit shade; the twin
  path could in rare cases take the pixel above instead.
- Normal indices past a normal table's length read whatever the shared table held last, as on the
  CPU, but "last" can differ in time (only invalid art).
- Cached hulls: the first frame of a new pose used `Blit_Block` (non-RLE depth stepping), later
  frames the cached RLE image. The GPU path always uses the cached pose's RLE record, i.e. the
  steady state.
- Where the twin path fell back to 8-bit images (page full, refused re-render), the GPU path is
  true colour. Lit vehicles at night with light casters and the first frame after the view comes
  on still use the CPU path (identical to before).
- If more vehicle images than the reserved quadrant holds were ever in view in one frame, the
  extra vehicles would not be drawn that frame. The scratch (2 M pixels) fills first and sends
  vehicles to the CPU path at record time, and every job image is no larger than its scratch
  areas, so this needs the shelf packer to waste more than half the quadrant [A, not reachable
  in practice; counted as `unplaced` in the log].

## 5. Memory and cost [E unless marked]

- GPU, new: scratch keys + texels 2048 x 1024 x 4 B x 2 = 16 MiB; section copies 8 B per voxel
  (a TS vehicle 2,000 to 10,000 voxels: 16 to 80 KB; all vehicle and aircraft models of a game
  about 5 to 10 MB, made on first use); per-frame upload buffers (48 B and a 1 KB shade table per
  drawn section, plus 32 B per render and 16 B per image): about 0.7 MB a frame with 200
  vehicles; VPL 32 KB. The page is the existing 64 MB one; twins now have three quadrants (48 MB).
- No longer needed for vehicles drawn this way: CPU voxel walks, plane walks, pinhole fills, the
  turret compositor's 8-bit work, the voxel cache fills (`VoxelStaticBuffer`, a 24 MiB static
  arena, stays allocated for the frozen path but stops filling), the true-colour twin cache
  (`VoxelTcCache`, up to 24 MiB, stops growing; emptied as before when the view goes off), twin
  and 8-bit atlas uploads and per-frame content hashes of these images. Nothing is deallocated
  early; memory that was in use for vehicles is simply no longer used.
- GPU time, 200 vehicles at 4K: 1 to 1.6 M voxels a frame through two short passes, about 0.85 M
  image pixels (up to three renders each) and about 2.5 M scratch pixels cleared: 0.2 to 0.5 ms.
  Dispatches: 2 per distinct section in view (30 to 80 typical) plus 2. Draw calls: unchanged.
  None of it runs when no eligible vehicle is in view (no job, no dispatch).
- CPU: per drawn section one normal table (36 normals TS, 244 RA2), 256 table entries and the
  corner work: about 3 to 10 us per section, 1.5 to 5 ms for 200 vehicles. Against before: a
  turreted vehicle walked turret and barrel on the CPU every frame (tens to hundreds of us each);
  a cached hull cost an RLE decode and a hash. Net: lower for turreted vehicles, possibly higher
  for turret-less ones until the per-section tables are memoised (follow-up 4 below).

## 6. Eligibility (when a draw stays on the CPU)

`TechnoClass::Gpu_Voxel_Eligible`: GPU world view frame drawn in true colour, the GPU can write
the page from compute, uncloaked and `VISUAL_NORMAL` (no stealth, translucency or hidden state:
the stealth shader and cloak groups read 8-bit silhouettes), not sinking, lit drawer without depth
buffer, no light casters recorded for the object (their outline comes from the 8-bit atlas).
Turreted: plus the compositor check above (section 4). Any refusal later (section not uploadable, scratch
full, a record the GPU would not show, a blit partly outside the tactical view) fails the job:
its records are never drawn and the very same code runs again on the CPU. A job's records only
draw after the bake places it. Units the player cannot see are never drawn (unchanged draw loop).

Other voxel users stay on the CPU path for now: building voxel turrets, voxel animations,
bullets, SHP vehicles with voxel barrels (`Unit_Draw_Shape`), all voxel shadows.

## 7. What was not done (the ordered list of the brief)

1. Static hull at exact transform: done (built, unrun).
2. Turret and barrel sections, HVA frames, recoil, aircraft attitude: done, by construction (the
   same `Draw_Voxel` calls with the same matrices are captured).
3. Real depth for voxel units: done for vehicles (section 10).
4. Lighting from normals in the light pass: not done; the existing direction-aware object gain
   keeps working (the normal code is in the page's alpha as before).
5. Simplifying workarounds (alpha mark, per-object light, hidden-object second draw): not done;
   all still work for GPU-drawn vehicles because the records are the same kind.

Follow-ups: casters and cloak silhouettes read from the voxel page so lit and cloaked vehicles
can use the GPU path; memoise the per-section shade tables (key: light, up, rotation, normal set,
palette serial); building turrets, voxel animations and bullets through the same jobs; a debug
compare frame that runs both paths and counts differing pixels (the strongest check short of
looking).

## 8. Log

`[GPUVOXEL] ready` / `not available` once; `[GPUVOXEL] turret compositor translation ...` once;
with every `[GPUSPRITE_STATS]` line: frames, jobs, drawn, failed, unplaced, no_scratch,
no_section, renders, sections, voxels, resident_sections, resident_kb.

## 9. Files

New: code/gpuvoxel.h, code/gpuvoxel.cpp, code/shaders/voxgpu_common.sh, cs_voxkey.sc,
cs_voxtexel.sc, cs_voxfill.sc, cs_voxclear.sc (+ generated headers),
modernization/tools/try_voxgpu_shaders.ps1 (compiles only these four),
modernization/tools/gpuvoxel_wrap_unit.ps1 (the one-off re-indent used on unit.cpp).
Changed: code/voxdrsys.h/.cpp (`Reset_Gpu`, `Render_Gpu`, `Prepare_Gpu_Section`,
`VoxelGpuRender`), code/voxlib.cpp (clear hook; `(std::min)` fix), code/techno.h/.cpp (capture in
`Draw_Voxel`, `Gpu_Voxel_Eligible`), code/unit.cpp (GPU-first loop in `Unit_Draw_Voxel`, job
records in `Unit_Blit_Voxel`, compositor check), code/aircraft.cpp (body), code/gpusprite.h/.cpp
(page quadrant and compute write flag, two record makers, emit branch, bake/submit/log hooks),
code/CMakeLists.txt and modernization/tools/build_shaders.ps1 (four compute jobs, new TU).


## Ground-layer draw order (IsoSort)

Vehicles, infantry and aircraft test depth but write none, so two overlapping units are pure painter's algorithm and the order is the order of `DisplayClass::Layer[LAYER_GROUND]`. That list is keyed on lepton Y alone (`ObjectClass::Sort_Y`) and is part of the lockstep simulation, so units that differ mainly along X could be drawn in the wrong order.

In the GPU world view, `Tactical::Draw_Objects` now draws the ground layer from a render-only sorted copy. The key is `Render_Coord().X + Sort_Y()`, so building and animation Y adjustments still apply; mobile objects use the interpolated position from `RenderInterp::Lerp`. The sort is stable, so equal keys keep list order. `Sort_Y`, `LayerClass::Sort` and `Sorted_Add` are unchanged; the other layers are not reordered.

Click picking (`Tactical::Get_Selectable_Object`) prefers the later-drawn candidate when it is within 8 distance units of the nearest one, so overlapping units pick what is drawn on top.

`[Video] IsoSort=` (default yes, INI only, no options row) turns the sorted copy off. The classic CPU view always uses list order. Known limit: units beside a large building can still be overdrawn by it when they are drawn before it, because buildings write depth and those units do not. GPU voxel vehicles write per-pixel depth (section 10), so records drawn after them (buildings, other vehicles, infantry) are tested against the vehicle's own surface; draw order only matters for the units that still write none (CPU-drawn vehicles, infantry, aircraft).


## 10. Per-pixel depth for GPU voxel vehicles (vox-depth, 2026-11-15; built, not run)

GPU voxel vehicles (`Unit_Draw_Voxel` jobs) write depth, one value per pixel, in the engine's
existing depth domain. Aircraft, CPU-drawn vehicles and every other record keep the stepped
record depth and write none, as before.

**Value.** The depth key of a vehicle pixel is the key of its screen row's ground (the record's
own row term: `0x8000 - tactical row + Get_Z_Adjust()`, the formula `Compute_Depth` uses before
its rounding) less the lift of the voxel drawn there. The lift is 4/3 of the voxel's height in
screen pixels over the object's origin: one unit per row down to the voxel's ground row, plus a
third of a unit per row of height, the slope `ZGRAD_90DEG` gives an upright face. For the
voxel view (`Get_Isometric_View_Matrix`, 60 degrees about x, then 45 about z) this is the true
orthographic view depth, `(ground row + height / 3) x sqrt 3`, so every pixel orders as the 3D
model does. On the vehicle's front face the value equals the stepped record's; behind the front
(roof, rear, far track) it is deeper, by the ground rows between; only a part whose ground row
lies in front of the image's bottom row (a long barrel reaching forward) comes out nearer. Two
units (`GPU_VOXEL_DEPTH_NEAR`, gpusprite.h) are taken off so the front foot is never
deeper than the stepped record there (the record rounds down to a multiple of 3). Keys are
whole numbers, written as `(key + 0.25) / 65535` like every other sprite.

**Pipeline.** `Prepare_Gpu_Section` (voxdrsys.cpp) computes the lift at the walk origin and per
x, y and z step from the section's box corners (`VoxelGpuSection::Lift`); `GpuVoxel_Add_Component`
puts it in instance words 10..13 (16 words per instance now). `cs_voxtexel` writes the winning
voxel's lift (float bits) to a third scratch buffer next to its texel; `cs_voxfill` carries it
through the pinhole fill (a filled hole takes the lift above, as it takes the texel) and the
composition, and stores it as 16-bit fixed point (lift x 64 + 32768, r high, g low) in the depth
page: RGBA8, the size of the GPU voxel quadrant (2048 x 2048, 16 MB), at the quadrant place less
the quadrant's origin. `cs_voxclear` empties the lift scratch with the others. The sprite record
has `p2.z = 2` and texel 5 = depth page place, the top row's ground key, 1 / page size;
`Sprite_Depth` (fs_gpusprite.sc) reads the lift and returns the key, for the colour pass, the
material pass and the hidden-object overlay alike. The record is drawn twice, a depth draw and
a colour draw (below).

**When.** `GpuVoxel_Set_Depth` is set on every vehicle job (unit.cpp `Unit_Draw_Voxel`) and
cleared when a too-tall vehicle crosses a bridge in two halves (`Unit_Blit_Voxel` fudge path:
its halves keep their own depth adjustments). A record writes per-pixel depth only if it also
tests depth, is opaque, not warped, and drawn with `ZGRAD_90DEG` (the locomotor's gradient;
another gradient keeps the stepped depth). The depth page is made when GPU voxels are first used
(`GpuVoxel_Available`); if it cannot be made, GPU voxels report unavailable and vehicles are
drawn by the CPU path as before. Colour is untouched: an unlit vehicle is the same pixels, only
what covers what changes.

**Two draws: own key for the depth, stepped key for the colour (mm22-zfight, after 0.2.34; not
built in the lane, not run).** Until 0.2.34 the record tested and wrote the voxel's own key. Every
other record stands nearer than its true surface: a building body is keyed by the shared
`BUILDNGZ` wedge, which falls a third of a unit per column from the footprint's front corner where
a wall on the footprint edge falls two thirds, and walls, sandbags, trees and animations by an
upright plane through their image's bottom row. So the rear of a vehicle parked in front of a
structure lost to it although the vehicle stands wholly in front. Measured on the GDI
Construction Yard (GTCNST frame 0, `BUILDNGZ` bytes after the -39 load bias): its right-front
slab lip keys 6 to 8 units deeper than the art's bottom row, the rear voxels of a vehicle in the
cell in front key up to about 5 units deeper than the lip, and the margin near the cut is 0 to 2
units and moves with the smoothed position and facing (the reported flicker). The stock stepped
key of the same record wins there by 11 to 17 units.

Now each per-pixel batch (`SpriteBatch::VoxDepth`) is drawn twice, from a batch pair that
`Emit_Record` makes (`DepthPass`, same quads):

- Depth draw: the voxels' own keys, depth test LESS, depth write, no colour (`u_spriteVoxHi.w = 1`;
  `fs_gpusprite.sc` returns right after coverage and the alpha test).
- Colour draw: per pixel the smaller of the record's stepped key and the voxel's own key, depth
  test LEQUAL, no depth write. `Sprite_Depth` returns this key everywhere except the depth draw,
  so the material pass and the hidden-object overlay use it too.

Result: the vehicle's colour shows wherever the stock game drew it (never cut by a structure,
wall or sandbag drawn before it that the stepped key beats), and the world depth ends exactly as
before: the smaller of what was there and the voxel's own key. Everything drawn after the vehicle
(infantry beside it, a vehicle in front of it, animations, buildings) is tested against the same
depth as in 0.2.34, so unit-against-unit order is unchanged. The material pass tests these
batches LEQUAL instead of EQUAL (gpu_lighting.md section 18). Vehicles now win depth ties against
what was drawn before them.

Limits: where a vehicle pixel shows only thanks to its stepped key, the depth there holds the
nearer record's key (the structure's), so the light pass places that voxel up to the difference
(about 6 rows on the yard's lip) in front of its true row; and a depth-writing record without baked
maps drawn later over such a vehicle with a key between the two can keep the vehicle's G-buffer
texel (lit as the vehicle). Two vehicles, in one batch or not: a later vehicle's stepped key can
show over an earlier one's part that reaches over it (a long barrel), as in the stock game's
painter's order. The classic view is unchanged.

**Effects of the depth.**

- Vehicle against vehicle: decided per pixel by the voxels' own keys, except where a vehicle's
  stepped key is nearer than its own (its rear), which then wins over the vehicle drawn before it.
- Vehicle against a structure drawn after it: the structure's depth test now sees the vehicle, so
  a vehicle in front of a large building is no longer overdrawn by it. Against terrain and
  structures drawn before it the vehicle shows at least where the stock game showed it.
- Things drawn after a vehicle that stand behind it are now hidden by it: infantry and CPU-drawn
  units behind it, animations, particles, depth-tested combat effects and weather particles.
  Animations and effects placed on a vehicle (muzzle flashes, hits, fire) are hidden where their
  own depth is deeper than the vehicle's surface there; this needs a look in game.
- Show hidden objects: GPU voxel vehicles now count as cover, so a unit near other cover that is
  behind such a vehicle is outlined where the vehicle hides it (gpu_hidden_objects.md).
- Light pass: these vehicles are lit per pixel from their depth and lift (gpu_lighting.md
  section 18); other unit pixels stay marked and the mark takes priority over the depth
  (gpu_lighting.md 3.1). A lamp flare behind a vehicle is hidden by it.

**Cost.** GPU memory: 8 MB lift scratch, 16 MB depth page. Per frame: one more word written per
winning voxel and per image pixel, one texture read per vehicle pixel. Vehicle pixels now write
`gl_FragDepth` with depth writes on, as structures already do (early depth test off for them).

## 11. Smooth vehicles: voxel images drawn at 2x and averaged (h22-voxel-supersample, 2026-11-20; not built, not run)

Why: the voxel remodel study (`_triage/study-voxel-remodel.md`) found that a vehicle shows about one
voxel per screen pixel, so a denser model adds nothing until the engine draws vehicles at a larger
internal scale. This is the engine half of that trial.

**Switch.** Options > Video > Quality "Smooth vehicles", `[Video] VoxelSupersample=` (default `yes`), a
local display setting (`OptionsClass::VoxelSupersample`). It works only in the GPU world view, on
true-colour frames, in the Modern HD look. Off, in the Classic look or in the classic view, nothing of it
runs: no larger pass is dispatched, no memory is held, no record carries the flag, and the picture is the
1x one bit for bit (the 1x passes and their buffers are untouched in every case).

**What it does.** Every GPU voxel job (section 2: vehicle hull, turret and barrel composed, aircraft body)
is rendered a second time at scale S = 2 into a separate hi scratch, with the same instances, keys and
shade tables:

- A voxel at the 1x drawer's 8.8 position (px, py) lands at `(px * S) >> 8`, `(py * S) >> 8` and covers
  2S x S pixels: the 2 x 1 splat grown with the scale. The largest walk key still wins, so overlap is
  resolved as at 1x. The study's 33.5 % holes came from a fixed 2 x 1 splat at 4x; with the splat grown,
  coverage per voxel is the same share of the image as at 1x.
- The pinhole fill grows too: a transparent pixel with a drawn pixel within S pixels above, below, left
  and right takes the nearest one above (at S = 1 this is the 1x rule). Same bounds, scaled.
- Renders are laid over each other in the 1x order onto a hi page (RGBA8, 4096 x 2048, the voxel page's
  encoding: colour index, shade, normal code).

The 1x image is still made exactly as before and stays the image for coverage, per-pixel depth, the
light pass's normals and lift, the hidden-object overlay and the material pass. Only the colour pass
changes: for a record whose job has a larger image (`p0.w = -(1 + x + 4096 y)`, its place on the hi
page), each opaque 1x pixel's colour is the mean of the drawn texels in its S x S block, each shaded
exactly as a 1x texel is (house colour remap and tint through the same colour table row, the light
band, the voxel shade, the sun's key light). Weather, damage look, per-object and direction-aware light
then work on that colour with the 1x pixel's normal. A block with no drawn texel keeps the 1x colour.
The silhouette therefore stays the 1x silhouette; the gain is inside the vehicle: edges between faces,
panel lines and shading steps are averaged in true colour instead of point-sampled.

**Unchanged by design.** Cloaked, lit-by-caster and Classic-view vehicles, building voxel turrets,
voxel animations, bullets and voxel shadows stay on the CPU path (section 6) and are not smoothed. EMP
and other tints act through the colour table row, which the averaged texels use too. The GPU path has
no image cache (each job is redrawn every frame), so there is no cache key to extend; section copies
(`_Sections`) hold voxel data and do not depend on the scale. Nothing feeds game logic: `VoxelCenterX/Y`,
`MaxSize`, the CRC and every simulation value are untouched.

**Zoom.** The camera zoom (and `TacticalMap->ZoomFactor`) magnifies the finished 1x scene after the
fact (`bgfxbackend.cpp` `Submit_Tactical_Zoom`, point sampled at whole factors, sharp bilinear between). Under zoom the vehicles are therefore
the same 2x-averaged images, enlarged. Drawing a vehicle at one rendered pixel per screen pixel under
zoom needs the world view itself (terrain, sprites, depth, light and post targets) rendered at the
zoomed size instead of magnified; that is not done.

**Memory and cost** [E, not measured; no benchmark was run]. Made on first use with the option on and
released when it is turned off or the look changes: hi scratch keys and texels 2048 x 2048 x 4 B x 2 =
32 MiB, hi page 32 MiB, total 64 MiB. Per frame: per drawn section one more key and texel dispatch
(8 atomic writes per voxel instead of 2), one fill dispatch (four times the 1x image pixels, up to four
reads more per hole pixel), one clear dispatch; in the sprite pass up to four more texel and four to
eight colour-table reads per vehicle pixel. A job whose larger areas do not fit (the hi scratch holds
about half the 1x scratch's renders, the page about half the quadrant's images) is drawn at 1x as before. The total is fixed at 67,108,864 bytes whatever the battle size or zoom.
The scale is a constant (`HI_SCALE` in gpuvoxel.cpp); the compute shaders accept 2 to 4, the sprite shader averages a 2 x 2 block and uses the larger image only at scale 2.

**Log.** With every `[GPUVOXEL]` line, while the option is on or its memory is held:
`[GPUVOXEL] smooth scale=2 x2_per_frame= x1_per_frame= hi_no_scratch= hi_unplaced= hi_kb=` (images per
frame drawn with a larger image and without one, renders refused for lack of hi scratch, jobs refused for
lack of hi page room, memory held). `resident_kb` on the line before is the section copies.

**Files.** New: code/shaders/voxgpuhi_common.sh, cs_voxhikey.sc, cs_voxhitexel.sc, cs_voxhifill.sc,
cs_voxhiclear.sc. Changed: code/gpuvoxel.h/.cpp (hi resources, capture, bake, submit, log,
`GpuVoxel_Job_Hi`, `GpuVoxel_Hi_Page`), code/gpusprite.cpp (`Emit_Record` flag, sampler 12
`s_voxHi`, uniform `u_spriteVoxHi`), code/shaders/fs_gpusprite.sc (averaged colour), code/options.h/.cpp,
code/shellsetup.cpp (row), code/CMakeLists.txt and modernization/tools/build_shaders.ps1 (four compute jobs).

**What a denser model file still needs before it can be installed** (study section 1.4; not done here):
`VoxelCenterX/Y` (`techtype.cpp`, slope tilt and shove in `drive.cpp`) and its type CRC input, `MaxSize`
(`objtype.cpp`: `Pixel_Dimensions`, the digging width) and the baked rotor detection (`aircraft.cpp`)
read voxel counts as sizes; they must come from the bounding box or a density divisor, and the CRC input
must not change with the file. Until then a 2x file changes slope behaviour and the multiplayer sync check.
