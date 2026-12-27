# True 32-bit colour (2026-11-14)

User decision: "True 32-bit." The game's colour range goes to 8 bits per channel overall (SHP
sprites, voxels, terrain), past the 256-colour palette and past the 16-bit 565 composite. Native
4K, sprite pixel = screen pixel, on by default once finished, no game-speed regression.

Tags: [V] verified by reading code, [B] built (ERRORS:0, shaders compiled with --Werror),
[A] assumed / not checked, [E] estimate. Nothing here was run: the game was not launched and no
screen was seen, so every visual claim is unverified.

## 1. What was built tonight (GPU world view only)

Files: code/gputerrain.cpp/.h, code/gpusprite.cpp/.h, code/shaders/fs_gputerrain.sc,
code/shaders/fs_gpusprite.sc, code/lightcon.h (two const getters: Get_Art_Palette,
Get_Tint_Mask). No new shader files (build_shaders.ps1 unchanged). draw.cpp sinks unchanged.
CPU drawing, view-off play and simulation are untouched. [B]

### 1.1 Two colour modes per prepared frame

- Parity (mode 0): exactly what was there before: 565 IntensityTranslator tables expanded with
  bit replication, the CPU's integer AlphaLightingRemap band, floored 565 blends, TC32 frames
  drawn from their 8-bit frame. [V]
- True colour (mode 1): every other frame of the GPU world view. [V]
- Chosen in GpuTerrain_Prepare_Tactical: `mode = view on AND not a compare frame AND the GPU has
  R32F + BGRA8 (+ RGBA8, RG8 for sprites) textures`. The terrain pass hands its mode to the sprite
  pass (GpuSprite_Set_True_Colour); the sprite pass forces parity on any frame whose CPU composite
  was captured for [GPUSPRITE_COMPARE]. [V]

### 1.2 Colour tables at full precision

- LightConvertClass drawers (tile drawers, house colour schemes, tint-cache converters):
  palette entry x per-level 16.16 scale (TcLighting.scales, built in Apply_Tint from the very
  same red/green/blue steps and interp loop as the 565 table; intensity scale for TintMask-false
  entries), clamped at 255, rounded instead of floored, not packed.
  GpuTerrain_Build_True_Colour_Table. [V]
- Plain ConvertClass drawers (AnimDrawer, NormalDrawer, VoxelDrawer/TiberiumDrawer, CameoDrawer,
  TerrainDrawer, 63 levels via Build_Remap_Table): they keep no palette, so each channel is
  recovered from all 63 rows (each row truncates different bits; ties prefer multiples of 4, the
  6-bit palettes the engine loads with `<<2`), then rescaled per row at 8 bits. [V code, A that
  ties are rare]
- Safety check: each rebuilt table, floored and packed to 565, must equal the drawer's own
  IntensityTranslator entry for entry, or the 565 values are used (counted: tc_fallback in
  [GPUTERRAIN_STATS] and [GPUSPRITE_STATS]). So true colour can only differ from the CPU by
  what 565 throws away. 1-level drawers (MouseDrawer, scheme Build_Converter, EightBitDrawer)
  always fall back. [V]
- House remap (SHAPE_REMAP tables) is baked into the sprite slot exactly as before, now over the
  8-bit table. [V]
- Unlit draws use the table's middle row (Translator = level (levels-1)>>1), checked by pointer;
  otherwise 565 fallback. [V]

### 1.3 Smooth lighting (no 64-level banding)

- GpuTerrain_Build_Smooth_Band reproduces AlphaLightingRemapClass's formula (default tint,
  same as AlphaLightingRemapInit.Init(levels) callers) without the final rounding, into an R32F
  256x256 table; every entry whose rounding does not give the CPU's band keeps the CPU band
  (count logged). [V]
- Shaders: the alpha-buffer value is taken as a float (light target * 127, not rounded),
  interpolated between its two band-table columns, and the colour is mixed between the two
  level rows around the fractional band. Rounded, both reduce to the parity choice, so which
  art is drawn never changes. [V code, A visual result]
- Shade row (cell TileBrightness, sprite intensity -> (261*x)>>11) is still an integer row of the
  band table. Interpolating it too is a small follow-up.

### 1.4 Exact blends in true colour

Translucent 25/50/75 and darken use exact factors (no 565 floor) via the same
ONE / INV_SRC_ALPHA blend; opaque unchanged. [V]

### 1.5 TC32 true-colour sprites (E1 sidecar)

Rules taken from tc_engine_glue.cpp, tc32/tc_blit.hpp, tc_light.hpp, tc_registry.cpp: [V]
- The 4x (or any scale) source is reduced once, on first use, by TcSprite::Build: alpha-weighted
  box filter to scale 1, crop snapped to whole logical pixels. The GPU uploads that same reduced
  frame, so sprite pixel = screen pixel and the rectangle is identical to the CPU's
  (window + base + (tf->x, tf->y), size tf->w x tf->h).
- Separate planes are honoured: accent (house ramp strength) and emissive go to an RG8 page at
  the same place as the RGBA8 page.
- Colour = TcShade without the 565 pack/dither: accent mixes `ramp_lut[luma]` (house ramp
  16..31 by luma, per drawer) into the art colour; emissive moves each channel's scale toward the
  intensity scale; colour x scale capped at 1. Scales come from the drawer's TcLighting, so ion
  storms and tints follow automatically (hashed per frame used, re-uploaded on change).
- Lighting: SHAPE_ALPHA lit unless darkened (TcPlanDraw), band from the drawer's level count,
  interpolated as in 1.3; unlit level (levels-1)>>1.
- Blend: TcPlanDraw's order (25/50/75, then darken, else opaque with partial alpha mixing).
- Depth: as Bit_Blit steps a block from the TC32 crop (that is the CPU sidecar path), not as
  RLE_Blit steps the 8-bit frame; ZWRITE read-write, ZREAD/ZGRAD read; a == 0 discards.
- Recorded only when Tc32_Try_Draw_Shape succeeded (so remap, predator, notrans, z-shapes and
  1-level drawers stay on the 8-bit frame as on the CPU). Atlas 2048x2048 RGBA8 + RG8, kept for
  the session, restart-on-full like the 8-bit page.
- Not copied on purpose: the CPU's ordered 565 dither (a 565 artefact).
- The Nod Laser Turret's lift and gun (`NTLASRUP`/`NALASRUP`, `LASERGUN`; `turretsink.cpp`, 2026-12-22) are
  drawn only when each has its twin; else the voxel gun. The registry is keyed by the SHP's address in memory, so
  a module that reads such a picture itself calls `TcRegistry::Forget` before `Tc32_On_Shp_Loaded`: a freed
  address would hand the new picture an old answer. [V] See sinking_laser_turrets.md.

### 1.6 Compare frames stay CPU-exact

- Every compare frame (Frame % CompareInterval == 0) is drawn in parity in both passes, view on
  or off; the view-off path never enters true colour at all. [V]
- Separate caches per mode: terrain `_DrawerSlots[2][1024]`, `_DrawerSlotMap[2]`, separate
  textures (RG8 565 table vs BGRA8 table, R8 vs R32F band); sprite `_Slots[2][128]`,
  `_LastSlot[2]`, `_Lut[2]`, `_Band[2]`, `_BandLevels[2][8]`. A slot verified in one mode cannot
  be served in the other. The true-colour slot hash also covers palette, tint mask and level
  scales (re-hashed when Apply_Tint bumps the generation). The 8-bit image atlas is shared:
  it holds palette indices, identical in both modes. [V]
- True-colour textures are created on first true-colour frame and released with the other view
  resources when neither the view nor a compare wants the passes. [V]

### 1.7 Not true colour yet in the view

- Voxels: they arrive as 8-bit images already quantised (section 2); they get the 8-bit tables
  and smooth light, nothing more. (Superseded: section 2.1, true-colour voxel twins.)
- Everything in the CPU overlay set (dx12_gpu_plan.md Stage 5 slice 1 list: lines, text, raw-lock
  effects, ground glows, particles, weather) and the sidebar: still the 565 composite.
- Units composed on the 8-bit surface (unit.cpp Bit_Blit) are still not recorded.
- Shade row not interpolated (1.3). 1-level drawers fall back to 565.
- The world target itself is BGRA8, so the end result is 8 bits per channel, no HDR.

### 1.8 Unverified

All of it on screen. In particular: that tc_fallback is 0 for LightConvertClass drawers (it
should be by construction; the check is there), how often plain-drawer recovery is ambiguous,
the TC32 placement against the CPU sidecar rectangle, the R32F band texture sampled with point
filtering on D3D12, and frame cost (tables are rebuilt only on tint change, TC32 frames uploaded
once; per-pixel cost is two to four more texture fetches).

## 2. Voxels: where colour is quantised today [V voxlib.cpp, voxdrsys.cpp, stbuffer.cpp, techno.cpp]

1. Normal -> shade row: VoxelNormalTranslateTable[normal] (Precalculate_Normal_Lookup, voxlib.cpp
   ~2340-2460) rounds the lighting dot product to one of VPLLUTCount (max 32) integer rows.
2. Row x colour index -> colour index: VoxelPaletteTranslateTable[row][color] (VOXELS.VPL),
   so lit voxel colour is a palette index again (voxlib.cpp ~1549, Draw_Voxel_* loops).
3. That index is written into VoxelDrawBuffer, 256x256 at 1 byte per pixel (voxdrsys.cpp:27).
4. The cache (VoxelStaticBuffer, 24 MB, stbuffer.cpp Add -> Line_Compress) stores those bytes RLE.
5. The image is blitted through a ConvertClass (scheme converter or VoxelDrawer) like an SHP:
   565 table, alpha band. The GPU view now makes step 5 true colour; steps 1-4 remain.

What true-colour voxels need: write per pixel (colour index, continuous light factor) or
(RGB, light) instead of VPL index: a 16-bit or 32-bit VoxelDrawBuffer companion plane,
a float/8-bit normal shade instead of the VPL row (computing the VPL's shading in RGB),
the static cache storing 2-4 bytes per pixel (24 MB -> 48-96 MB [E], in a 32-bit process),
the turret EightBitSurface compositor widened, and the sprite pass recording that plane.
Optional VXC sidecar for colours beyond the 256 voxel palette (DESIGN.md 2.4).
Not implemented: it changes voxdrsys/voxlib/techno/unit/stbuffer, outside this task's files,
and the CPU must keep drawing the same 8-bit voxels for view-off play. Contained version for
later: GPU-only "shade plane" recorded alongside the 8-bit voxel image (light factor per
pixel from the normal), consumed only by the view.

### 2.1 Done (2026-11-14, built, never run): true-colour voxels in the GPU view

Files: code/voxtc.h (new, header only), voxlib.cpp, voxdrsys.cpp, stbuffer.cpp/.h,
techno.cpp (Draw_Voxel, Techno_Render_Voxel_Object, Techno_Blit_Voxel), unit.cpp (two lines),
gpusprite.cpp/.h, shaders/fs_gpusprite.sc. Build ERRORS:0, shaders 54 outputs (--Werror),
ctest 19/19 (voxeldraw goldens unchanged: no drawer was touched). [B]

Colour model [V code, A visual]:
- VOXELS.VPL row r is palette x shade[r] matched to the nearest palette entry
  (VoxelPaletteLibrary::Calculate_Lookup_Table; remap colours stay in the remap range). The
  per-row brightness is recovered by a least-squares fit over all 255 colours
  (sum P.Q / sum P.P, P = colour, Q = VPL[r][colour]) and interpolated linearly between rows.
- Precalculate_Normal_Lookup keeps, beside the rounded row, the same light before rounding in
  eighths of a row (VoxelTc::NormalShadeCode, same wrap/ambient/sky/gain, same ceiling).
- A voxel pixel in the view = drawer colour of the voxel's own colour index (the sprite pass's
  true-colour colour-table slot: palette x tint x level, house remap baked in, lighting band
  interpolated) x the fitted shade at its continuous row, capped at 1 as the VPL caps it. At a
  whole row it is the VPL row's brightness, in between it is smooth: the same vehicle, without
  the 32-step banding and without the nearest-palette-colour hue shifts.

What runs, only while the view draws a true-colour frame (VoxelTc::Enabled, set per frame in
GpuSprite_Begin_Frame: view active, not a compare frame, GPU has the formats) [V]:
- Plane: after each lit section drawer (the only drawers the game uses: lighting on, z-buffer
  off) Draw_Voxel_Tc_Plane walks the same spans, same direction, same 8.8 steps and delta table,
  and writes colour | code << 8 | (row + 1) << 16 into a 256x256 uint32 companion plane
  (VoxelTc::Plane, 256 KB static) at the same two pixels. The 8-bit buffer is not touched. Any
  other drawer (unlit, z-buffer, NormalType 0) or a shadow stamp marks the render, which keeps
  its 8-bit image. Only the written range of the plane is cleared at Reset.
- Coverage stays the CPU's: a pixel takes the plane value only if the CPU's 8-bit pixel equals
  VPL[row][colour]; a hole closed by Fill_Voxel_Pinholes takes the pixel above's plane value (as
  the fill copied that pixel); anything else keeps the CPU's own index at unit shade. Transparent
  exactly where the 8-bit image is 0. Depth, clipping, blend and rectangle are the 8-bit record's.
- Images: 16 bits per pixel (colour | code << 8). GPU page: one RGBA8 4096x4096 texture
  (R index, G/B shade 3.13, A 255), four 2048 quadrants; when full, another quadrant with room,
  else the least recently used quadrant not used this frame is emptied (records carry the
  quadrant generation and fall back to the 8-bit image if theirs was emptied).
- Record kind: no new SpriteRecord kind; the 8-bit voxel record (KIND_BLOCK / KIND_VOXEL_RLE)
  carries its twin's place (VoxTcX/Y/Quad/Generation) and Emit_Record switches p0.xy to it and
  sets p2.w = 2 on true-colour frames only, so the screen rectangle, depth stepping, blend,
  light band, colour-table slot and NotDrawn rules are literally the same record's. The shader
  reads s_voxTc (sampler 8) and multiplies the slot colour by the shade. Voxel shadows (darken)
  and NOTRANS blocks never get a twin.
- Compare frames: VoxelTc is off on them (no planes, no twins), and Emit only uses a twin when
  the frame's mode is true colour, which a captured compare frame never is. [GPUSPRITE_COMPARE]
  measures the 8-bit path as before.

Coverage of voxel draws [V code]:
- Cached bodies (Techno_Draw_Voxel hit): key = (index table, key, CPU cache entry, arena
  generation; VoxelStaticBuffer.Reset bumps the generation, so every flush, facing-mode switch
  and arena overflow invalidates exactly as the CPU cache does). GPU page hit: no CPU work.
  Else the twin comes from VoxelTcCache, else the object is rendered once more (render only)
  and used only if its 8-bit image equals the cached one byte for byte (a refused key is not
  retried). Cache fills (miss path) keep the twin of the render just made.
- Uncached draws through Blit_Block from the voxel surface (turrets on turretless paths,
  aircraft bodies, tilted/tunnelling vehicles, bullets, voxel anims, building voxel turrets):
  the twin is built from the plane in GpuSprite_Record_Bit_Blit, keyed by content.
- Turret compositor (unit.cpp, 8-bit compose surface): body (cached or not), turret and barrel
  writes keep their true-colour pixels in a compose store (colour, code, the 8-bit pixel the
  EightBitDrawer translation should leave, composition stamp; VoxelTc::Begin_Compose at both
  composition starts); Unit_Blit_Voxel's record builds the twin from it and takes a kept pixel
  only where the composed 8-bit pixel matches. SHP pieces in the compositor stay 8-bit.
- Not covered: voxel shadows (darken, colour irrelevant), z-buffer or unlit drawers (not used
  by the game), the specular light table (unused), anything blitted from a non-voxel surface.

Cost [V code, E figures]:
- View off: one bool test per section render (copy of the drawer argument skipped), one per
  normal-table build, one compare in Reset, one per composition start; per frame
  Set_Wanted(false) is two compares. No drawer, cache or blit changed.
- View on, true colour: per section render a second walk of the same voxels (plane), per
  cache fill one Build_Image and one compress; per cached draw one hash lookup when the twin is
  on the GPU page; per uncached draw one Build_Image, one 2-byte/pixel hash and (only for content
  not seen) one upload. Uncached voxels were already rendered every frame; the extra is the
  plane walk (cheaper than the drawer: no VPL lookup into the 8-bit buffer) and the image build,
  not a second render. Turreted units in the compositor additionally decode their cached
  body's twin and 8-bit image each frame (about one image's pixels). A re-render happens once
  per cached image when the view comes on or after the twin was dropped.

Memory budget:
- Process: VoxelTcCache 16 MiB cap (compressed 2 bytes per drawn pixel, LRU, entries
  allocated individually; emptied when the view goes off), plane 256 KB static, compose store
  100 KB (160x160 x 4), per-call scratch below 300 KB. So at most about 17 MB more while the
  view is on, about 0.3 MB (static) when off. VoxelStaticBuffer (24 MiB) unchanged.
- GPU: 64 MB (RGBA8 4096^2), created on the first true-colour frame that places a twin and
  released with the other true-colour resources. Upload staging per new image is transient
  (bgfx::copy).
- Log: [GPUSPRITE_VOXTC] with every [GPUSPRITE_STATS] line (attached, drawn, uploads, failed,
  quadrant evictions, page entries; CPU cache images/KB/hits/misses/adds/evictions).

What remains:
- Everything above is unrun: the look, the fit (print the fitted row scales once against the
  file's own shade ramp if it is ever known), the share of pixels that fall back (add a counter
  if the first look shows banded patches), page churn and the frame cost.
- Supersampling/edge AA of voxel images does not exist on the CPU, so none here.
- Voxels drawn from VXC/true-colour voxel art (DESIGN.md 2.4): colours beyond the 256 voxel
  palette still need a sidecar; this change keeps the palette's colour and only removes the
  lighting quantisation.
- The level (tint/day-night) is still a level row of the drawer's table, as for every sprite.

## 3. What remains before the whole game is true 32-bit (ordered)

Effort is engineering days [E]; risk is of breaking parity or play.

1. Compare run with the view on and off (CompareInterval, user's go-ahead) to get the first
   [GPUTERRAIN_COMPARE]/[GPUSPRITE_COMPARE] figures and tc_fallback counts; by-eye check of true
   colour versus parity (toggle the option). 0.5 day, low risk. Gate for everything below.
2. Finish the view's content: the CPU overlay set drawn into an RGBA overlay or as GPU
   lines/quads/text over the world target; unit.cpp 8-bit-surface units recorded; readers of
   composite pixels (cloak shimmer, IonBlast, optical camouflage, ground-light Glow_Draw) as GPU
   passes. 8-15 days, medium risk (many small writers).
3. Make the view fast enough to be default: stop CPU rasterisation inside the tactical rect
   while the view is on (sinks record and return), composite restore/upload of that rect off,
   AlphaBuffer/DepthBuffer writes off, keep Draw_It side effects. Measure against view off
   (no game-speed regression is the bar). 8-12 days, medium-high risk.
4. Voxels in true colour (section 2): shade plane, cache widening, turret compositor. 6-10 days,
   medium-high risk (raster loops, cache memory). Built 2026-11-14, see 2.1; left: the first
   look and the counters.
5. Interpolate the shade row; 1-level drawers get proper 8-bit tables (keep their palette via a
   getter on ConvertClass); weather/ion tint as continuous light. 2-3 days, low risk.
6. View on by default (the flip): option default yes, compare parity accepted, CPU path kept as
   the fallback when the GPU lacks the formats or for checksum runs. 1-2 days plus a soak,
   medium risk.
7. Sidebar, HUD, menus: the sidebar is CPU-drawn 565 (SidebarDrawer, 1-level ConvertClass); the
   v2 shell screens (shellscreen.cpp, shelldialogs.cpp, shellmenu.cpp) lock surfaces and write
   pixels into the 565 surfaces, and text is CPU (GDI/fonts) [V by grep only, not traced]. Move
   to a BGRA8 UI layer (CPU BGRA8 surface uploaded as its own texture, or GPU quads), cameos via
   the true-colour tables. 6-10 days, medium risk.
8. Movies (VQA via the movie code): decoded to the 565 surface today [A]; decode to a BGRA8
   texture and present directly. 2-3 days, low risk.
9. True-colour art pipeline for the remaining SHPs and terrain: TC32 sidecars for the other
   infantry/vehicles/buildings/anims (tooling exists: truecolor32 tc32tool, converter), a tile
   sidecar format for terrain (RGB + Z per tile, theater-keyed), GPU atlases in RGBA8, CPU path
   keeps the 8-bit art. Per asset the work is art; engine work 5-8 days, low-medium risk.
   Memory: RGBA8 is 4x the 8-bit atlas; at 1x a full infantry set is about 1 MB per sprite
   [E from DESIGN.md]; GPU memory, not process memory, once uploaded.
10. CPU fallback stays 565: DSurface::PrimaryColorMode, the blitters and the TC32 CPU path (with
   dither) are untouched; nothing to do except keep it building and correct. Ongoing, low risk.
11. Savegame/network: none. All of this is render-only; ShadowFrame/FogFrame and simulation are
   untouched; the view is already forced off under Spawner_Frame_Checksum. Keep asset packs out
   of Compute_Game_CRC. Review only.
12. Memory in the 32-bit process: true-colour tables live in GPU memory (terrain BGRA8 table
   64 MB, R32F bands, sprite tables, TC32 pages 24 MB) [V sizes]; process-side scratch is
   transient. Watch the bgfx upload staging (CPU copies of each update) and the voxel cache
   growth in step 4. Ongoing.

## 4. Infantry art pipeline (2026-11-16)

The other infantry types get TC32 sets derived from the redesigned light infantry and dressed as their
cameos show: `modernization/tools/graphics/infantry_sheet/` (README.md for the steps, INVENTORY.md for
the types and the order). An image tool redraws a grid of the finished 4x E1 frames as the new unit;
the scripts cut that sheet back into key frames, complete the unit's own sequence layout by the E1
method and write `<Image>_4x.TC32`, `<Image>_1x.TC32` and a palette SHP with the original's frame count,
so the registry rule above (canvas and frame count equal to the SHP) holds. `tc32_write.py` is the
`tc32tool import` rules in Python and reproduces the parked `E1GDI.TC32` and `E1NOD.TC32` byte for byte;
`tc32_read.py` checks a file the way `Tc32File::Parse` and the registry do. Nothing from it is installed.
