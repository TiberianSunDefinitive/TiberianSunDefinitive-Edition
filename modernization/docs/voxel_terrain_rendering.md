# Voxel and terrain rendering: unrevealed terrain, voxels, terrain proposals

Status: shroud and voxel items marked IMPLEMENTED are built (ERRORS:0) but have not been
seen in game yet (no launch was allowed while they were written). Everything else is a
ranked proposal.

## 1. Unrevealed terrain (shroud)

### 1.1 How it was drawn
- `Tactical::Render_Shroud` -> `Tactical::Draw_Shroud` -> `CellClass::Draw_Shroud_And_Fog`
  for every cell in a dirty/scrolled/full-redraw area.
- `Tactical::Cell_Shadow` builds an 8-neighbour index from `IsMapped` and maps it through a
  256-entry table to a SHROUD.SHP frame: `-1` nothing, `-2` solid (frame 0), `0..46` edge pieces.
- The frame is written as raw values into the per-pixel **alpha buffer** (`AlphaBuffer`,
  127 = neutral, 0 = black). Every tile, object and sprite is multiplied by that alpha at
  draw time, so unexplored cells come out black, and the edge frames put a stepped,
  diamond-quantised darkening on the revealed cells next to them.
- Fog of war (`Special.IsFogOfWar`) uses FOG.SHP the same way, plus `Draw_Fog_Shape` (half
  intensity, additive into the alpha buffer).
- The result: hard, tile-stepped edges, an instant pop when a cell is revealed, and flat
  black over everything unexplored.

### 1.2 How other games do it (for reference)
- **RA2/YR:** same family as TS (SHROUD.SHP edge tiles on a cell grid, alpha-darkened). The
  art has softer gradients, but edges still step per cell and reveals pop. YR's fog of war
  darkens explored but unseen ground with a second set of tiles.
- **C&C3 / Generals (SAGE):** a low-resolution shroud texture (about one texel per cell)
  sampled with filtering in the terrain and object shaders. Edges are smooth, reveals fade
  over a short time, and the explored-but-unseen state is a darkened, desaturated look
  rather than black.
- **OpenRA:** a cell-grid shroud renderer choosing edge sprites from the neighbour mask
  (with an extended index for corners), drawn as an overlay layer. Mods often ship
  smoother edge art. There is no time fade by default.
- Common thread in the modern approach: keep the authoritative visibility per cell, make
  presentation a filtered low-res mask, and animate the mask, never the visibility.

### 1.3 IMPLEMENTED: soft shroud (GPU mask in the present pass)
Design: **hybrid**. The CPU still draws the solid black of unexplored cells (`-2`, frame 0)
exactly as before, so nothing hidden ever depends on the GPU, timing or a lapsed overlay.
Only the stepped edge frames on *revealed* cells (`ShadowFrame >= 0`) are left out. Their job
moves to a GPU overlay drawn in the bgfx present pass (zero CPU pixels):

- `code/shroudfx.cpp`/`.h` (new): a per-cell mask covering cell space `[0,N)^2`
  (N = PlayRect.W + PlayRect.H + 2), at S = 2..4 texels per cell (the texture is at most 1024^2).
  - Per cell: `Revealed` (IsMapped || IsVisible, as the CPU drew it) and an eased
    `Level` (0 revealed .. 255 unexplored).
  - Texel darkness = max over cells within 2 of `Level * (1 - smoothstep(0, 1.6, dist))`,
    with distance measured from the texel to that cell's square in cell space. This gives a
    ~1.6-cell feather that is fully dark exactly at the diamond boundary, where the CPU black
    begins, so there is no seam. Corners round off naturally.
  - Texel = BGRA8: alpha = transmission of what is beneath, rgb = haze intensity (darkness
    times map-anchored CloudNoise256, 45-100%).
  - Over unexplored cells the transmission stays 1, except in a ~0.3-cell sliver at the
    border needed for seamless bilinear filtering. So UI text drawn over the black (mission
    text, banners) is not darkened further; it only gets the faint haze added.
  - **Reveal fade:** a changed cell joins an active list and its level eases toward its
    target over 0.35 s of wall-clock time, so the fade is the same at any frame rate. Only the
    5x5 neighbourhoods of changed or easing cells are rebuilt, and only their bounding box is
    uploaded. Re-shrouding (gap generators) fades the other way. A change found during a full
    redraw (scenario start, load, radar jump) snaps instead. Resync (a full rebuild from the
    map) happens on a new map size, when re-enabled, or on a Frame jump of more than 60 (load).
  - Change detection costs no scan: `CellClass::Draw_Shroud_And_Fog` calls
    `ShroudFX_Note(CellID, IsMapped||IsVisible)` for exactly the cells the CPU shroud pass
    redraws (one compare per cell).
- `code/bgfxbackend.cpp`: `Backend_Set_Shroud_Mask_Size`, `Backend_Update_Shroud_Mask`,
  `Backend_Set_Shroud_Overlay`, `Submit_Shroud_Overlay`. One textured quad, using the same
  affine iso uv mapping as the GPU clouds, anchored through TacPixel so it scrolls with the
  map. Blend: `dst = tex.rgb * haze_tint + dst * tex.a` (ONE, SRC_ALPHA), drawn after the
  clouds so the haze is not cloud-shaded. It is scissored to the tactical rect, so the
  sidebar and radar are untouched. It lapses after 3 presents without a refresh (main menu,
  score screens) and is held with the clouds while the in-game menus are up
  (`Backend_Hold_Cloud_Overlay`).
- `code/video.cpp/.h`: `Video_*` wrappers (sidebar-side offset as for the clouds).
- `code/tactical.cpp`: `ShroudFX_Begin/End_Shroud_Pass` around `Render_Shroud`, and
  `ShroudFX_Update` right after the cloud overlay hand-off in `Tactical::Render`.
- `code/cell.cpp` `Draw_Shroud_And_Fog`: note the state, then skip edge frames while the soft
  shroud is active.
- Active only when: the presenter can make the texture, no fog of war, not `Debug_Map`, and
  not a `Spawner_Frame_Checksum()` run (those keep the classic CPU shroud byte for byte).
  Otherwise the classic edges are drawn as before.
- Logic untouched: what is revealed, `Cell_Shadow`, `IsMapped`, the alpha clears, and the
  sim RNG are not changed. Nothing is saved or CRC'd.
- Cost: BENCH field `shroudfx` (`BENCH_SHROUDFX`, printed in the gscreen BENCH line). In steady
  state it is a few branches plus the uv hand-off. During reveals: about 400 multiply-max
  operations per rebuilt cell (tables precomputed), and a sub-rect texture upload. A full
  rebuild on load is O(N^2) cells, a one-off. GPU: one full-tactical-rect quad, one bilinear
  fetch per pixel.

Known limitations / to check in game:
- Like the clouds, the overlay applies to everything in the composite tactical rect, so
  in-world UI drawn in the feather band (health bars, placement cursor, screen text) is
  darkened there. Fully unexplored areas only get the faint haze added.
- Shroud is flat (Z = 0) in TS, and the mask matches that. On high plateaus the CPU black and
  the mask stay aligned, because both are flat.
- Cells that change while off screen are noticed only when they scroll in, so they fade at
  the screen edge.
- If SHROUD.SHP frame 0 is not exactly the cell diamond, a 1-px rim could show. That would be
  visible at the first look in game. The fix would be to bias the feather by 1/8 cell.
- Tunables (top of shroudfx.cpp): FEATHER 1.6 cells, FADE 0.35 s, haze tint (0.085, 0.095, 0.125).

### 1.4 Proposals (shroud)
1. **Animated haze:** add a second slow-drifting noise term (the cloud texture with a time
   offset) multiplied into the haze quad. Needs either a custom shader or a second blended
   quad restricted to the haze (alpha). Cheap on the GPU.
2. **Fog-of-war look:** extend the mask with a second level ("explored, not visible"), drawn
   as a desaturating, darkening multiply instead of FOG.SHP, the way C&C3 does. Needs a
   custom bgfx shader (desaturation) or an approximation with a multiply.
3. **Custom shroud shader** (bgfx `shaderc` at build time): smoothstep on the GPU (S=1
   texture, 16x less upload), animated noise, and a vignette at the map edge.
4. **Shroud-aware UI:** draw the in-world UI after the overlay. That needs UI on its own
   layer, which ties in with the phase-3 GPU compositor (phase3_gpu_design.md).

## 2. Voxels

### 2.1 How they are drawn
- `VoxelDrawSystem` (voxdrsys.cpp) renders a model into a 256x256 8-bit buffer
  (`VoxelDrawBuffer` plus `VoxelDrawZBuffer`), with layers transformed by the HVA matrices.
- `VoxelLibrary::Render_Object` picks one of 16 drawers (orientation x zbuffer x lighting x
  normal set). Each walks the RLE columns with 8.8 fixed-point deltas and writes every voxel
  as a **2x1 pixel pair**. The colour index is remapped by
  `VoxelPaletteTranslateTable[VoxelNormalTranslateTable[normal]][colour]` (VPL, 32 rows, 16 neutral).
- `Precalculate_Normal_Lookup(light)` builds the normal->row table. The classic version was
  a truncated Lambert term: rows 0..16, everything facing away from the light was row 0.
- Results are cached per key (facing, frame, etc.) in `VoxelStaticBuffer` / `VoxelIndexClass`
  (techno.cpp `Techno_Draw_Voxel*`). Unkeyed draws (key -1) render every frame.
- Shadows: `Render_Shadow` stamps the flattened silhouette (index 1), then `ShadowCast::Draw_RLE`
  draws it with the soft/leaning shadow parameters.
- Facing: the cache key quantises the facing, so rotation steps between cached facings.
  The exact facing count per object type was not checked for this note.

### 2.2 IMPLEMENTED
1. **Normal lighting quality** (`voxlib.cpp`, `Precalculate_Normal_Lookup(light, type)`):
   wrapped Lambert (wrap 0.30), an ambient floor of 0.24, rounding instead of truncation, and
   a gain of 1.06 capped at neutral+1 (and at VPL LUTCount-1). Back faces go from row 0 to
   row ~4, the terminator from 0 to ~7, and square-lit faces from 16 to 17. Models read as
   lit volumes rather than half-black silhouettes, with less banding. Cost: one pass over the normal table (36 or 244 entries) per
   voxel render (a cache fill), which is negligible. The specular overload (unused) is unchanged.
2. **Pinhole filling** (`voxdrsys.cpp`, `Fill_Voxel_Pinholes`, called at the end of both
   `VoxelDrawSystem::Render` overloads): a transparent pixel whose 4 neighbours are all drawn
   takes the colour above it. This closes the specks of ground that showed through rotated
   models (and their shadow stamps). It is bounded by the drawn region (about 60x60) and runs
   once per voxel render, so once per cache fill for cached images.

Both are render-only. They do change composite pixels, so a frame-checksum comparison
against an older build will differ wherever voxels are on screen. The sim CRC is unaffected.
Not measured: neither has a BENCH field of its own. Their cost is inside the existing
voxel draw/cache cost, and the pinhole pass is O(region) beside an O(voxels) render.

### 2.3 Proposals (voxels), ranked
1. **Day/night and ion-storm tint into the normal table** (cheap, cache-time): fold
   `LightSourceClass::Get_Smooth_Ambient/Tint` into AMBIENT/GAIN at precalc time. The voxel
   cache key must then include a quantised ambient bucket (e.g. 8 levels), or a global
   generation bump must flush the cache on ambient change. Today the blit's `brightness` and
   the cell converter carry the time of day uniformly. This would make dark sides darker at
   night, which is more convincing.
2. **Light direction from the scene:** `VoxelLightSource` is a fixed vector. Align it with
   the shadow-cast direction (`ShadowCast::Params_For`) so voxel shading and shadows agree
   (that also needs the cache flush above).
3. **More facings for smoother rotation:** double the body facings in the cache key (memory x2 for body images; check how VoxelStaticBuffer evicts before doing this). Interpolating
   at render time between cached facings is not viable for 8-bit indexed images. Do it after
   measuring cache hit rates with a BENCH counter.
4. **Supersampled cache render (true voxel AA):** render the cache image at 2x into a 512^2
   buffer (the 8.8 fixed-point steps allow it) and downsample with a palette-aware box filter
   (majority index + edge coverage into a 1-bit alpha). This removes stair-stepping and
   pinholes properly. Cache-time cost about x4 per fill. The 16 drawers need a scale
   parameter, so it is a medium-size change.
5. **Edge AA at blit:** the composite is 565 with no alpha, so real AA needs either (4) or a
   coverage mask stored alongside the cached RLE image, blended on blit. That is a per-pixel
   cost limited to voxel edges, so keep it tightly bounded.
6. **Dynamic point lights:** add a coloured rim/fill from nearby `LightSourceClass` sources
   by biasing the normal table toward the light's direction (one extra dot product per
   normal at precalc). It needs a cache key bucket per light direction, so it suits unkeyed
   or rarely drawn objects first.

## 3. Terrain proposals (not implemented)
Ranked by value / cost:
1. **Tile transition smoothing (blend masks):** at clear/rough/sand/pavement boundaries,
   blend the two tile sets with a noise-modulated alpha in the *tile cache* (cache-time, once
   per tile variant pair), not per frame. TS LAT already defines the transition sets; add a
   2-4 px dithered/blended seam along LAT edges when baking. Medium effort, high visual gain.
2. **Cliff shading (ambient occlusion by height):** per cell, darken the cell colour
   (`Update_Cell_Colors` path) by a term from neighbouring height differences: cells at a
   cliff foot get -10..20%, cliff tops get a slight rim. Computed once per relight, with zero
   per-frame cost. It fits the existing cell lighting (RGB per cell) path.
3. **Water animation:** TS water tiles are static. Options: (a) GPU, a subtle animated
   normal/specular shimmer quad masked to water cells (needs a water-cell mask texture like
   the shroud mask, built once per map); (b) CPU, palette-cycling a few water ramp indices.
   (a) fits the present-pass model and costs nothing on the CPU.
4. **Height-aware lighting on slopes:** ramp tiles already carry light, but a directional
   term from the same light as the voxels (see 2.3-2) would unify object and terrain shading.
5. **GPU terrain pass** (phase3_gpu_design.md, `OPENTS_GPU_TERRAIN`): the long-term home for
   all of the above as shaders (blend masks, AO, water), with the CPU tile cache only as a
   fallback.

## 4. Voxel best-practice audit (CPU path)

Scope: the CPU voxel path as it ships now (voxlib.cpp drawers, voxdrsys.cpp, the voxel image
cache, locomotor draw matrices, unit/aircraft/building voxel draws). GPU voxels are stage 4/6
of dx12_gpu_plan.md and are not repeated here. Built ERRORS:0, ctest 19/19 (voxeldraw goldens
unchanged: no drawer was modified). Not yet seen in game (no launch allowed).

### 4.1 How the pipeline actually works (checked in code)
- World pixels are 1:1 game pixels at every resolution. 4K shows ~27x the 640x480 map area,
  it does not scale models up. `TacticalMap->ZoomFactor` is a present-time rescale of the
  finished frame, so voxels need no zoom LOD of their own (the GPU sampler is the "mip").
- One voxel projects to about 1.41 x 1.57 px through the iso matrix (Rx -60, Rz -45). The
  drawers splat 2x1 px at the voxel's min corner, painter's order within a section (axis
  traversal from the anchor corner, which is a correct back-to-front order for orthographic
  unit cubes), sections sorted by max Z, **z-buffer off** (init.cpp `Disable_ZBuffer`).
- Lighting: one fixed view-space light (`VoxelLightSource`, 45 deg) mapped per normal index to
  one of the VPL's 32 rows (16 = neutral), 8-bit indexed output, house colours via the VPL's
  remap-aware rows plus the blit converter.
- Cache: images are RLE'd into one 2,000,000-byte arena (`VoxelStaticBuffer`), keyed per type by
  (HVA frame, ramp, Dir32); when the arena is full, every type's index is dropped and the
  arena reset, so everything on screen re-renders. Turrets, barrels, aircraft bodies, tilting
  vehicles, debris and projectiles are never cached (render every frame).
- Facings: the sim keeps 16-bit facings (DirType, 65534 steps) and RenderInterp already
  interpolates them between ticks, but every voxel was drawn at the nearest of **32** facings
  (`As_Radian32` / `As_Dir32` in the locomotors and in the unit turret draw), so bodies and
  turrets snapped in 11.25 deg steps however slowly they turned.

### 4.2 Gaps against best practice
Associated games/tools (OpenRA's model renderer, XCC/VXLSE, the ModEnc VXL/HVA notes, PPM
lighting threads) and general sprite/voxel practice (pre-rendered sprite pipelines, voxel
splatting, MagicaVoxel/Teardown-style shading, 0fps "voxel lighting") were compared with the code:

| # | Practice | Status before | Action |
|---|----------|---------------|--------|
| 1 | Normals table chosen **per section** (TS NormalType 2 = 36 normals, RA2 4 = 244; also 1/3) | One table built from **layer 0**'s NormalType; vanim used layer 0's type even when drawing another layer | **Fixed** |
| 2 | Light taken into **section space through the full transform** (incl. HVA matrix) | Light went through the object matrix only; HVA-rotated sections (animated parts, multi-section models) lit as if unrotated | **Fixed** |
| 3 | Sub-pixel accurate projection | 8.8 deltas truncated toward zero: steps biased short (up to ~0.25 px over a long model) and sign/facing dependent (wobble while rotating) | **Fixed** (rounded) |
| 4 | Smooth rotation: many facings, interpolated render facing | 32 hard facings for body, shadow, turret, aircraft | **Fixed** (128 cached / exact uncached, interpolated) |
| 5 | Cache sized for the working set; observable | 2 MB arena for 640x480, flush-all when full, no counters | **Fixed** (24 MiB + BENCH line) |
| 6 | Hemisphere (sky/ground) ambient instead of flat ambient | Flat ambient floor | **Added** (cheap, cache-time) |
| 7 | Splat >= projected footprint (gap-free) | 2x1 splat < 1.41x1.57 footprint, pinholes; Fill_Voxel_Pinholes closes 1-px holes | Kept (see 4.4) |
| 8 | Depth-correct section composition (z-buffer) | Sections sorted by max Z only; z-buffer drawers exist but are off and use a strict `>` on an 8-bit depth that rejects same-depth nearer voxels in a back-to-front walk | Not changed (see 4.4) |
| 9 | Supersampled cache images / edge AA | None | Not done (see 4.4) |
| 10 | Light matching the scene / shadows | Voxel light and `VoxelShadowLightVector` derive from the same angle, so they agree horizontally; ShadowCast's lean is separate | Proposal 2.3-2 stands |
| 11 | Gamma-correct lighting | Lambert term mapped linearly onto VPL rows | Checked, not changed (see 4.4) |
| 12 | Baked per-voxel AO | None | Not done (see 4.4) |

### 4.3 IMPLEMENTED (render-only; sim, RNG and saves untouched)
1. **Per-section normals and light** (`voxdrsys.cpp` Prep_For_Object, `voxlib.cpp`
   Render_Object). `Precalculate_Light` still builds the classic table and now also remembers
   the view-space light. `Prep_For_Object` stores the light and the world "up" vector in each
   section's own space (`Orthogonal_Inverse(transform)`, renormalised because HVA matrices can
   carry a little scale, light magnitude kept). `Render_Object` rebuilds the normal->row table
   for that section's own NormalType (1-4) before dispatching the drawer. The flag is consumed
   by `Render`, so a render that does not call `Precalculate_Light` (shadows, the specular
   overload) keeps the classic single table. Cost: one 36/244-entry loop per section per
   render (i.e. per cache fill). For single-section TS models this changes nothing by itself;
   they change only through items 2 and 3.
2. **Hemisphere ambient** (`Precalculate_Normal_Lookup(light, up, type)`): the ambient floor
   is scaled by `1 + 0.35 * dot(n, up)`, so shadowed faces turned to the sky keep more light
   than undersides, which grounds models and separates top plates from skirts (the standard
   sky/ground ambient of pre-rendered sprite pipelines). The old 2-argument call is the same
   function with up = 0 (unchanged output). Tunable `SKY` next to WRAP/AMBIENT/GAIN.
3. **Rounded fixed-point projection** (`Render_Object`): `lround(value * 256)` instead of
   truncation for the anchor and the three step vectors.
4. **Smooth rotation** (`voxel.h`/`voxel.cpp` `VoxelFacing`, locomotors, unit/aircraft/building
   draws). See 4.5.
5. **Cache arena 2 MB -> 24 MiB** (`_voxel.cpp`) and counters: `stbuffer.h` Used/Capacity,
   `VoxelStats` (defined in voxlib.cpp so the tests link) and a new log line every 128 frames:
   `BENCH voxcache renders= shadows= fills= flushes= relights= used=KB/KB`. `renders` is the
   per-frame voxel cost driver (misses + uncached turrets/aircraft); `flushes` should stay 0.
6. `Prep_For_Object` looped over `FACING_COUNT` corners; now `VOXEL_BOUNDS_COUNT` (both are 8,
   so no behaviour change, just the right constant).

### 4.4 Checked and deliberately not changed
- **Splat size (2x2) and the z-buffer** live inside the twelve drawers that the voxeldraw
  goldens pin to the original assembly. A 2x2 splat also dilates every silhouette by a row.
  The pinhole pass already closes the 1-px holes the 2x1 splat leaves. Enabling the z-buffer
  would need the depth test changed to `>=` (back-to-front walk) and a 16-bit depth; worth
  doing only for multi-section models, which vanilla TS barely has. Both belong to the GPU stage.
- **2x supersampled cache images**: the cache stores 8-bit palette indices that the blitter
  remaps (house colours, VPL rows) and converts at blit time, with only 1-bit coverage. A 2x2
  downsample cannot average indices (it would leave the remap range and break house colours)
  and has nowhere to store fractional coverage, so the gain is only slightly better sampling
  at 4x the fill cost. Real edge AA needs an alpha/coverage plane in the cache format plus a
  blending blit (proposal 2.3-5) or the GPU path.
- **Gamma-correct lighting**: the VPL rows are artist-authored display-space multipliers (the
  built-in fallback ramp starts at 0.6x, not 0), so they already encode the perceptual
  response; applying a 1/2.2 curve on top would double-count and wash models out. Rows stay a
  linear function of the (wrapped, hemisphere) light.
- **Dithering vs banding**: shading is per normal index (36 TS normals are 36 flat facets),
  one row per facet, so there is no gradient to dither. Rounding (previous batch) already
  removed the systematic half-row loss.
- **Baked per-voxel AO**: needs a per-voxel brightness term, which the drawers cannot take
  (they look up row = table[normal]). Doable as a drawer variant that reads an AO byte per
  voxel precomputed at load from the decoded occupancy grid (cheap: once per model). Left for
  a change that may touch the goldens deliberately, or for the GPU stage.
- **Specular**: the specular overload exists but is unused; TS/RA2 art is not authored for it
  and a highlight cached per facing would be view-correct anyway. Not enabled.
- **Light direction**: kept fixed (cached images would otherwise need a light bucket in the
  key or a flush on change; proposals 2.3-1/2 describe that).

### 4.5 Smooth rotation (user request)
- **Sim facing resolution**: DirType is 16 bit (65534 steps); ROT turns it by a few hundred
  units per tick. RenderInterp already records body (`PrimaryFacing`) and turret
  (`SecondaryFacing`) every tick and lerps them the short way round for the frame being drawn.
  The voxel path threw this away by snapping to 32.
- **Now**: `VoxelFacing::Scope` is opened at the top of `UnitClass::Unit_Draw_Voxel` and around
  the aircraft shadow/body draw. Inside it, `LocomotionClass::Draw_Matrix/Shadow_Matrix`,
  `HoverLocomotionClass::Draw_Matrix` and `FlyLocomotionClass::Draw_Matrix/Shadow_Matrix` call
  `VoxelFacing::Apply`:
  - cached poses snap the interpolated facing to **128** facings (2.8 deg) and fold that index
    into the cache key (`key * 128 | index` where it was `key * 32 | dir32`);
  - uncached poses (aircraft bodies, vehicles tilting on slopes, tunnel digging) use the
    exact interpolated angle;
  - unit turrets use the exact interpolated turret angle (`Turret_Relative`), barrels follow;
  - building voxel turrets (not tracked by RenderInterp) use the exact sim facing
    (`Exact_Radian`), so they turn in ROT-sized steps rather than 11.25 deg steps.
- **Never touched**: `Draw_Matrix(NULL)` (TechnoClass FLH / fire coordinate path) and every
  call outside a Scope return exactly the classic Dir32 angle; the classic 1999 visual mode and
  frame-checksum runs keep Dir32 everywhere (byte-identical keys and images). Switching mode
  flushes the voxel cache once, because the key layouts differ. No sim facing is written.
- **Not smoothable**: SHP units, infantry and SHP turrets (and the voxel barrel that SHP units
  draw to match their 32 turret frames) only have the frames in their art; they still snap.
  Rotor blades are procedural (aircraft.cpp) and unchanged.
- **Cost**: per frame, a cached body/shadow is still one RLE blit. Turrets and aircraft bodies
  were already rendered every frame, so exact angles cost nothing extra. The extra cost is
  cache fills while turning: a type's 180 deg turn touches up to 64 new facings instead of 16
  (each fill ~ one turret-sized render, shared by every unit of that type and facing).
- **Memory**: a cached image is about 0.5-2.5 KB (RLE of 8-bit indices; typical TS vehicle
  ~1.3 KB, shadow ~0.8 KB). Per type on flat ground, all 128 facings of body + shadow is
  ~270 KB (was ~67 KB at 32). Thirty types fully rotated is ~8 MB; slopes add per-ramp images
  only for units standing on them. Hence the 24 MiB arena (+22 MiB address space versus the
  old 2 MB; pages are only touched as they fill). Measure with the `BENCH voxcache` line: if
  `used` approaches capacity or `flushes` > 0 in a large battle, raise the arena or drop
  CACHED_FACINGS to 64 (one constant in voxel.h plus `Cached_Index`).

### 4.6 What remains (ranked)
1. Verify in game: rotation smoothness, turret/body alignment while turning, multi-section
   models (e.g. Mammoth Mk II legs) now lit per section, and the `BENCH voxcache` numbers in a
   big battle at 4K.
2. Cache turrets (key = ramp, body index, turret index, recoil, frame): today every turreted
   vehicle renders its turret every frame, the largest remaining per-frame voxel cost. Needs the
   NOTRANS compositing flag kept off the turret pass and a key budget; with 128x128 facings
   the key space is large, so quantise turrets to 64 when cached.
3. LRU or per-type eviction instead of flush-all.
4. AO byte per voxel (4.4) and a coverage plane for edge AA (2.3-5), if not left to the GPU stage.

Sources consulted: ModEnc VXL/HVA pages (normals per section, 32 cached facings per axis,
1 voxel ~ 1 px at 1:1, section order), PPM forum threads on the TS/RA2 normal tables and the
voxel light source (OpenRA light pitch/yaw, OpenRA ignoring the VPL), 0fps.net "voxel lighting".
