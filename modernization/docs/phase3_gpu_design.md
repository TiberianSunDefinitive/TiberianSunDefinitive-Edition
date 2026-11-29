# Phase 3: GPU tactical rendering (terrain + shroud first)

Status: design + milestone 1 prototype (code/gputerrain.h/.cpp, code/shaders/*.sc). Compile-time off.

## 1. Where we start

- The tactical view is drawn entirely on the CPU into CompositeSurface, 16-bit B5G6R5, up to 3840x2160.
  video.cpp Video_Present_Playfield uploads it (Backend_Update_Rect, at x = sidebar width when the
  sidebar is on the left) and Backend_Submit_Present draws one textured quad into VIEW_PRESENT, then
  bgfx::frame(). bgfx runs single-threaded (renderFrame before init), D3D12 by default.
- Frame cost at 4K: ~44-60 ms. Terrain (Tactical::Render_Tiles -> Draw_Tiles -> CellClass::Draw_It ->
  IsometricTileTypeClass::Draw_Tile) ~17 ms; shroud (Tactical::Draw_Shroud -> CellClass::Draw_Shroud_And_Fog,
  SHROUD.SHP/FOG.SHP into the alpha buffer, AlphaShapeClass::Draw_All) ~9 ms.
- Terrain is incremental on the CPU: full redraw, or pan strips (xpanrect/ypanrect) plus CellRedraw
  and DirtyAreas. Tiles write DepthBuffer (IsHasZData sub-tiles: cliffs, ramps, extra images) and
  objects drawn later depth-test against it.
- Tiles: TMP sub-tiles are 48x24 8-bit diamonds (index 0 = transparent), optional "extra" image
  above the diamond (cliff faces) with its own Z data, per-sub-tile Height/RampType. Lighting:
  each cell has a LightConvertClass `Drawer` (shared by cells with identical tint) plus
  `TileBrightness` (1000 = unlit) applied through the IntensityTranslator/brightness remap; the
  effective colour is a function of (palette index, drawer, brightness).

## 2. Target composite

Order, all in one bgfx frame, frame-sized targets (composite resolution, before window scaling):

1. VIEW_GPU_TERRAIN (RT_TERRAIN, BGRA8, frame size; plus D16 or R16 depth): instanced terrain
   quads (+ extra images), smudges later.
2. VIEW_GPU_COMPOSITE (RT_SCENE, BGRA8): full-screen pass = RT_TERRAIN, then the CPU object
   overlay (RGBA, alpha-keyed) on top.
3. VIEW_GPU_SHROUD: shroud/fog multiplied over RT_SCENE (shroud covers objects too, so it is last
   among world layers; this is exactly where the CPU puts it).
4. VIEW_PRESCALE / VIEW_PRESENT as today, sampling RT_SCENE instead of the uploaded frame for the
   tactical rectangle; the sidebar keeps the CPU upload path.

View ids must ascend in that order (bgfx executes by id); today PRESCALE=0, PRESENT=1, so the new
views take 0..2 and the existing ones move up. Prototype (milestone 1) does not do this yet: it
draws into VIEW_PRESENT in Sequential mode beneath the frame quad and blends the CPU frame at 50%
over it so both are visible.

### 2.1 Keeping CPU objects correct

Objects (units, voxels, buildings, overlays, anims) stay on the CPU for now and depth-test against
DepthBuffer, which terrain cliffs and buildings write. Plan:

- Keep a CPU depth-only terrain pass: for cells whose sub-tile IsHasZData (or Ramp != 0 or has extra
  data) the CPU still writes Z exactly as Draw_Tile does with use_z, but skips colour writes.
  Flat clear cells write a constant per-cell Z ramp that DepthBuffer->Fill/Update already produce,
  so most cells cost nothing. This keeps object occlusion bit-identical. Cost estimate: <3 ms
  (only Z, only Z-carrying tiles, ~10-20% of visible cells on typical maps).
- The CPU draws objects into a separate overlay surface (same size as the composite) that is cleared
  to a key colour each frame (or carries a 1-bit coverage mask). Upload as B5G6R5 + R8 mask, or as
  BGRA8 with alpha from the mask (conversion in the existing Build_Convert_Table path). The composite
  shader takes overlay where mask=1, terrain otherwise. Translucent object effects that today
  blend into terrain pixels (shadows, SHAPE_TRANSLUCENT, alpha shapes, ion storm) need either
  a premultiplied RGBA overlay or move to the GPU first: shadows are the main case; use a second
  R8 "darken" channel (shadow coverage) applied in the composite shader as terrain*0.5.
- Dirty rectangles: with terrain on the GPU the overlay must be fully re-uploaded, or tracked by
  dirty rect. 3840x2160x2 bytes = 16.6 MB per full upload; at 60 Hz that is ~1 GB/s, well inside
  PCIe but it costs ~3-5 ms of CPU memcpy/staging. Use the dirty-rect list the CPU already keeps
  (DirtyAreas, CellRedraw, object render rects) to upload only touched rows; see 5.
- Fallback: when the pass is unavailable (shader creation failed, renderer without the needed
  formats, user option), the CPU path draws terrain and shroud into the composite exactly as today.
  Both paths share all simulation-facing code; switching is per frame and needs a full redraw.

## 3. Terrain on the GPU

### 3.1 Tile atlas (R8, palettized)

- At theater load (after IsometricTileTypes are loaded) walk every IsometricTileTypeClass, every
  sub-tile record and every variant; copy the 48x24 diamond (and the extra image, rect ExtraX/Y/W/H)
  into an R8 atlas. 4096x4096 R8 = 16 MB holds 85x170 = 14450 diamond slots; TS theaters have
  ~3-6k sub-tiles including variants, so one atlas page is enough; extra images pack into the same
  atlas with a shelf packer.
- A slot table maps (ITType, SubTile, Variant) -> (slot, extra slot, extra offset). Built once,
  rebuilt on theater change. Upload is one-time (~16 MB), not per frame.
- Z data: a second R8 atlas with the same layout holds the tile's Z bytes (IsHasZData) for when
  depth moves to the GPU (milestone 5). Not needed while the CPU keeps the depth-only pass.

### 3.2 Palette + light LUT

- Texture 256 x N BGRA8 (prototype: N=64). Column = palette index, row = light level.
- Exact path: one row per distinct (LightConvertClass drawer, brightness) pair in view. Fill the row
  by running the drawer's remap on indices 0..255 and expanding the resulting 565 colours to 8888,
  i.e. the GPU reads the same table the CPU blitter reads. Pairs are few (dozens) except near
  radial lights; allocate rows from a small LRU (N=256 rows = 256 KB), rebuild a row only when its
  drawer changes (Init_Drawer / Recalc_Light already mark cells dirty).
- Approximate path (prototype): row = TileBrightness * 32 / 1000 scaling the base palette.
- Instance carries the row coordinate, so lighting is a texture lookup, not shader arithmetic.

### 3.3 Instances

- Static unit quad (4 verts, 6 indices). Per-instance 16 bytes: frame x, frame y, atlas slot,
  light row (float4). Milestone 2 may pack to 8 bytes (int16 x/y, uint16 slot, uint8 row, flags).
- Visible cells at 4K: ~80 columns x ~180 half-rows ~ 14.4k cells, plus extra images/cliff pieces;
  ~230 KB/frame via bgfx transient instance buffer (default transient pool 6 MB is plenty).
- Cell list: produced by the same diagonal walk as Tactical::Draw_Tiles over the whole TacticalRect
  every frame (data gathering only, no blits; target <0.5 ms). Order is back to front, so painter's
  order reproduces CPU overdraw for overhanging extra images without GPU depth.
- Fragment: sample R8 atlas (point), discard index 0, sample LUT at (index, row).

### 3.4 Shroud on the GPU (good first real win, independent of objects)

- R8 texture, one texel per map cell (map is at most 512x512, so <=256 KB), value = ShadowFrame/FogFrame
  packed (shadow in low nibble group, fog in high, or two R8 textures). Updated by the existing
  Cell_Shadow calculation only for cells whose value changed (Map reveal events) with
  updateTexture2D on a bounding rect.
- SHROUD.SHP and FOG.SHP frames packed into an R8 atlas (alpha/darken values).
- Pass: instanced quad per visible cell (same cell list), shader looks up the frame from the cell
  texture, samples the shape atlas and multiplies RT_SCENE (blend DST_COLOR, ZERO or a darken
  factor). Frame -2 = solid black, -1 = skip (cull on CPU or discard).
- Since shroud already draws over objects on the CPU, this pass needs no depth and no overlay
  changes: it can ship before GPU terrain by drawing it over the uploaded CPU frame in VIEW_PRESENT
  (frame-to-window transform as in the prototype). That removes ~9 ms immediately.

## 4. Frame flow (bgfx)

    tactical Render():  cell walk -> GpuTerrain_Begin_Frame(cells, view)       [CPU, ~0.5 ms]
                        CPU depth-only pass (Z cells), CPU objects -> overlay   [CPU]
    video Present:      Backend_Update_Rect(dirty rows of overlay, sidebar)      [upload]
                        view 0 terrain  -> RT_TERRAIN   (GpuTerrain_Submit)
                        view 1 composite-> RT_SCENE     (terrain + overlay + shadow darken)
                        view 2 shroud   -> RT_SCENE     (multiply)
                        view 3 prescale / view 4 present (unchanged logic, source RT_SCENE)
                        bgfx::frame()

Formats: RT_TERRAIN and RT_SCENE BGRA8 at frame size (33 MB each at 4K); overlay B5G6R5 + R8
mask (or BGRA8 when 565 sampling is unavailable, mirroring _FrameIs565). Classic 1999 mode keeps
nearest sampling; the LUT path is exact, so classic stays index-faithful.

## 5. Upload budgets (4K, per frame)

| item | size | when |
|---|---|---|
| instance data | ~230 KB | every frame |
| shroud cell texture | <= 256 KB, usually a few bytes | on reveal |
| LUT rows | 1 KB per row | on light change |
| atlas | 16 MB | theater load |
| object overlay | up to 16.6 MB (565) + 8.3 MB mask | dirty rows only; target < 4 MB typical |

## 6. Later: GPU lighting and sprites

- Radial lights (LightSourceClass) and Tiberium glow: instead of baking them into per-cell drawers,
  render a light accumulation target (R11G11B10 or RGBA16F, frame size or cell resolution) with one
  additive quad per light, then the terrain shader multiplies the palette colour by the
  accumulated light. Classic mode keeps the LUT path; modern mode uses the light buffer (smooth
  falloff instead of per-cell steps). Ion storm and global tint become uniforms.
- Sprites (SHP) and voxels: SHP frames go into an R8 atlas like tiles; objects become instanced
  quads with house remap as a LUT row (remap tables are just more LUT rows). Depth: tile Z atlas
  -> GPU depth buffer (R16), sprites carry their Z gradient (ZGRAD_GROUND/90DEG) as a per-instance
  plane, so GPU depth test replaces DepthBuffer. Voxels: either render voxels with real meshes or
  keep the CPU voxel cache and upload frames as sprites. Once objects are GPU, the overlay and the
  CPU depth pass go away.

## 7. Milestones and acceptance tests

Common harness: BENCH timings (BENCH_TACTICAL, BENCH_CELL, BENCH_SHROUD, new BENCH_GPU_TERRAIN_CPU
for the cell walk) on the standard benchmark save, checksummed bench run, 4K, D3D12. Pixel tests use
a readback (bgfx::readTexture / screenshot callback) of RT_SCENE vs the CPU composite of the same
frame, converted to 565; report max channel error and % pixels differing.

1. M1 (done, prototype): gputerrain.h/.cpp, shaders, CMake (OPENTS_GPU_SHADERS), backend hook under
   OPENTS_GPU_TERRAIN. Debug diamonds from a supplied or generated cell list, R8 atlas -> LUT.
   Accept: default build byte-identical behaviour (flag 0); flag 1 + shaders shows the diamond grid
   under the half-transparent CPU frame on D3D11/D3D12/Vulkan; no bgfx validation errors.
2. M2: tactical cell list (patch in the report) + real atlas from IsometricTileTypes + exact LUT
   rows from LightConvertClass. Accept: with CPU terrain colour writes disabled and objects off,
   RT_TERRAIN vs CPU terrain-only composite: >= 99.9% pixels identical, max error 1 LSB of 565
   (rounding of 565->888); pan across 3 theaters; cell walk < 0.5 ms.
3. M3: GPU shroud/fog (cell texture + SHP atlas) over the CPU frame. Accept: pixel diff vs CPU shroud
   within 1 LSB on >= 99.5% (alpha shape rounding), BENCH_SHROUD drops from ~9 ms to < 1 ms CPU.
4. M4: object overlay + CPU depth-only pass; composite order of section 2; CPU terrain colour pass
   off. Accept: full-frame diff vs CPU path >= 99.5% identical on the benchmark save over 600
   frames (units on cliffs, bridges, buildings behind ramps checked explicitly); BENCH_TACTICAL
   drops by >= 15 ms at 4K; frame time not worse at 1080p.
5. M5: GPU depth (tile Z atlas), shadows on GPU, then sprite atlas and instanced SHP objects.
6. M6: light accumulation buffer for radial lights/Tiberium glow in modern mode; LUT path retained
   for classic mode.

Fallback check in every milestone: forcing GpuTerrain_Init to fail (or OpenGL renderer without
the shader binaries) must yield the CPU path with identical output and no crash.

## 8. Open questions

- Is the composite always placed at (sidebar width, 0) in the frame, and is TacticalRect.X always 0?
  Draw_It adds TacticalRect.Y only; the cell-list patch assumes the same.
- Does any CPU effect read terrain pixels back from the composite (e.g. ion storm, translucent
  shapes, AlphaShapeClass lighting) after terrain is drawn? Each such reader must move to the GPU or
  read RT_TERRAIN back, which we want to avoid.
- D3D12 in this bgfx revision takes DXIL (s_6_0) for embedded shaders; shaderc needs dxcompiler.dll
  next to it. Confirm DXBC is not also accepted, else s_6_0 can be dropped.
- shaderc is not built (thirdparty/CMakeLists.txt forces BGFX_BUILD_TOOLS OFF). Decide: build it
  in-tree when OPENTS_GPU_SHADERS is on, or commit generated .bin.h headers like the imgui ones.
