# DirectX 12 GPU rendering plan (2026-11-11)

Status: plan only. Nothing here is implemented. It builds on `phase3_gpu_design.md` (terrain and
shroud on the GPU), `phase1_design.md` (byte-identical CPU optimisations) and `ROADMAP.md`, and it
corrects several points in phase3 that the code does not support (section 1.4).

Conventions: one BENCH unit is 16 TSC cycles (ROADMAP). Millisecond figures below assume the
Ryzen 9 7950X3D reports a 4.2 GHz TSC (Win32_Processor.MaxClockSpeed), so 1M units is about
3.8 ms. That conversion reproduces ROADMAP's 19-21 FPS for the old `gscreen=12.2M` logs
(12.2M units = 46 ms), but it is an assumption until Stage 0 adds a wall-clock frame time.
Every gain figure is a projection, not a measurement.

## 1. What "DX12 support" means today, and the goal

### 1.1 Today

- bgfx is initialised with the Direct3D 12 backend (`Backend_Init`, bgfxbackend.cpp; the log says
  `Video: renderer is Direct3D 12`). The GPU's whole job per frame is: one texture update of the
  composite (3840x2160 B5G6R5, 16.6 MB, `Backend_Update_Rect` with `bgfx::makeRef`), an optional
  integer pre-scale quad into `_PrescaleTarget`, one present quad, and up to three cloud/dust
  overlay quads (`Submit_Cloud_Overlay`). D3D12 is a swap chain and a blit.
- Every pixel of the world is produced by CPU software rasterisers into 16-bit surfaces:
  tiles (`IsometricTileTypeClass::Draw_Tile`, isotype.cpp), shroud/fog and alpha lights
  (`CellClass::Draw_Shroud_And_Fog`, `AlphaShapeClass::Draw_All`), SHP shapes (`Draw_Shape`,
  `Blit_Block`, `Bit_Blit`), voxels (voxlib.cpp `Draw_Voxel_*` into `VoxelDrawSystem::Get_Surface()`
  then `Blit_Block`), Tiberium haze and light glows (`Glow_Draw`, `TibHaze_Resolve`, tactical.cpp),
  weather (`IonStormClass::Weather_Render`).
- The prototype in gputerrain.h/.cpp is compiled out (`OPENTS_GPU_TERRAIN 0`) and draws debug
  diamonds only. `rhi_framegraph` / `clustered_lighting_bridge` are called from
  `Backend_Submit_Present` and `Tactical::Render` but do no GPU work (ROADMAP); the
  `audit_graphics_performance.md` benchmarks describe standalone harnesses, not the engine. This
  plan does not build on them. They stay untouched until Stage 6, where the clustered light
  bridge is replaced, not extended.

So the honest statement is: the game uses Direct3D 12 for presentation only. "DX12 support" for
rendering does not exist yet.

### 1.2 Goal

The GPU rasterises the tactical view. The CPU's job shrinks to walking the simulation state it
already walks and emitting compact draw lists (instances), with the existing CPU rasterisers kept
as the reference implementation and as an automatic fallback (shader/device failure, non-D3D
backends) until parity is proven and long after. Sidebar, dialogs and GDI-backed surfaces stay
CPU for now.

### 1.3 Where the time actually goes now (corrects phase3's premise)

Latest log at `C:\Westwood\SUN\Debug\DEBUG_11-11-2026_08-51-40.LOG` (4K, B5G6R5, three BENCH
lines, units of 16 cycles):

| field | units (M) | ms at 4.2 GHz | meaning |
|---|---|---|---|
| gscreen | 3.60-4.34 | 13.7-16.5 | whole `GScreenClass::Render` |
| glow | 1.97-2.37 | 7.5-9.0 | `BENCH_GLOW`: Tiberium scan + light/glow build + glow/haze pixel pass |
| blit | 1.09-1.30 | 4.2-4.9 | `Blit_Display`: composite upload + `bgfx::frame()` |
| tactical | 0.65-1.21 | 2.5-4.6 per call | `Tactical::Render`, per-call mean |
| objects | 0.16-0.20 | 0.6-0.8 | `Draw_Objects` (this scene; earlier battle logs showed 0.8-1.0M = 3-4 ms) |
| cell, shroud | <0.001 | ~0 | tile cache hit: `dirtyrebuild=128`, `fullredraw=0` per 128 frames |

Findings:

1. The Phase 1 tile cache already made steady-state terrain and shroud nearly free
   (`gscreen` was 12M units in the 09-Nov logs). Phase3's "terrain 17 ms, shroud 9 ms" is the cost
   of a full redraw, a pan strip or a relight. It matters while scrolling, which these logs do
   not appear to cover (needs a scroll scenario, Stage 0).
2. In this scene the largest single item is the CPU glow/haze pass, then the 16.6 MB composite
   restore + upload. Both are post-effect style work with no dependence on depth or per-pixel
   lighting, so they are the cheapest things to move first.
3. The BENCH fields do not decompose cleanly: `tactical` is documented as a per-call mean over
   three calls, yet `3 x tactical + blit` exceeds `gscreen`. Stage 0 adds a wall-clock frame time
   and finer fields instead of guessing.

### 1.4 Corrections to phase3_gpu_design.md

| phase3 says | code says | consequence |
|---|---|---|
| Shroud is a multiply over the finished scene (`DST_COLOR, ZERO`) | The 16-bit `AlphaBuffer` (127 = neutral) is a per-pixel light index consulted at draw time by every blitter: terrain computes `translate[srcpx \| light[aptr[x]]]` (isotype.cpp `Draw_Lit_Tile_Pixels`); `SHAPE_ALPHA` shapes and voxels do the same via `Bit_Blit` (blit.cpp:229-380). Shroud and fog write the buffer, not the colour | A post-multiply is only approximately the same: the real result is a non-linear table lookup quantised to bands. The GPU needs its own light render target that sprites and tiles sample (section 3.3) |
| LUT row per (drawer, brightness) pair | colour = `IntensityTranslator[band << 8 \| index]`, `band = AlphaLightingRemap(shade(TileBrightness))[alpha]` (alphalighting.h `Get_Table`, `(261*level)>>11`, 63 intensity levels) | Two small tables, not N rows: a 256x256 band remap and a 256x64 palette LUT per `LightConvertClass` drawer |
| Alpha shapes blend like a darken | `BrightnessTable[shape][old] = clamp(old * shape / 127, 0, 255)` (alphashp.cpp, `Calculate_Brightness_Table`): a multiply with 127 neutral | Expressible with fixed-function multiply blending into a float light RT (3.3) |
| "terrain 17 ms / shroud 9 ms per frame" | cached; only paid on pan/dirty/full redraw | Re-order priorities (section 4) |
| Open question: DXBC vs DXIL on D3D12 | `bgfx/embedded_shader.h` maps Direct3D12 to the `_dxil` variant and Direct3D11 to `_dxbc` | D3D12 needs s_6_x DXIL. Keep s_5_0 only for the D3D11 fallback |
| Open question: shaderc | Not built (`BGFX_BUILD_TOOLS OFF`), no shaderc.exe anywhere under `C:\Westwood\SUN`; Windows SDK 10.0.26100 has x86/x64 `dxcompiler.dll` | Section 7 |

## 2. bgfx or raw Direct3D 12

Decision: stay on bgfx for every stage in this plan. Revisit raw D3D12 only if one of the
trigger conditions below is measured, and then only for that subsystem.

Why bgfx is enough:

- Already linked, already working in the 32-bit build (the clang-cl shim headers and the aligned
  allocator exist), with a runtime renderer choice (`Options.Renderer`, D3D11/Vulkan fallback) that
  protects older GPUs and Wine/VM setups.
- The feature set the plan needs is present in this revision (cc51d43, July 2026), verified in
  renderer_d3d12.cpp: instancing, compute, image load/store, indirect draw, texture blit,
  texture read-back (`readTexture`), D3D12 GPU timestamp queries (`TimerQueryD3D12`), B5G6R5
  texture format, framebuffers with depth, blend equations MIN/MAX, `DST_COLOR`/`INV_SRC_COLOR`
  blend factors, 256 views, 64K draw calls.
- The workload is 2D: tens of thousands of instanced quads per frame at most. bgfx's per-draw
  overhead is irrelevant at that scale, and the frame is a handful of passes.
- Single-threaded bgfx (`renderFrame` before `init`) matches the engine's re-entrant presents
  (`Video_Present` can nest from dialogs).

What raw D3D12 would buy, and why it is not needed yet:

| raw D3D12 capability | needed for | verdict |
|---|---|---|
| Bindless sprite atlases / descriptor tables | thousands of distinct textures | Atlases are used instead; 2-3 pages cover tiles, SHP, voxel sprites |
| ExecuteIndirect / GPU-driven culling | very large object counts | CPU already culls; counts are small |
| Explicit barriers, aliasing, async compute | squeezing GPU time | The GPU will be far below 3 ms on the target card |
| Root signature control, mesh shaders | none | not applicable |
| HDR10 swap chain, DirectComposition, tearing | HDR output | bgfx exposes HDR10 via reset flags; verify when Stage 6 gets there |

Trigger conditions to reconsider: GPU time per frame above 4 ms on the 4090 after Stage 5 and
attributable to bgfx state changes; a need for bindless that atlasing cannot satisfy; HDR output
that bgfx cannot provide. Until then, raw D3D12 would add a second renderer to maintain in a
32-bit build with no benefit.

## 3. Target architecture

### 3.1 Principles

1. The GPU re-implements the CPU's three-buffer model, not a different look: a colour target, a
   depth target, and a light target (the AlphaBuffer equivalent). Matching the model is what makes
   pixel parity testable.
2. Palette indices stay 8-bit on the GPU. Art is uploaded once as R8 atlases; colour is a lookup
   at fragment time, which is what keeps Classic mode index-faithful and makes house colours,
   ion-storm tints and cloak effects table swaps instead of re-rasterisation.
3. CPU draw order is GPU draw order. Objects are emitted in the order the existing `Draw_It`
   code calls the blitters, via sinks at the existing choke points (3.5). Instance buffers keep
   submission order; bgfx executes a view's draws in submit order in Sequential mode, so equal-depth
   ties (`zptr >= pixeldepth` passes, later wins) resolve the same way.
4. Nothing the GPU does is ever read back into game logic (section 6).
5. The CPU path is not deleted. It is the reference, the fallback and the source of golden
   checksums.

### 3.2 Frame graph (all bgfx views, ascending ids)

Current ids: `VIEW_PRESCALE = 0`, `VIEW_PRESENT = 1`. New layout, introduced in Stage 0:

| view | target | content | introduced |
|---|---|---|---|
| 0 `VIEW_SCENE_UPLOAD` | RT_SCENE (BGRA8, composite size, + D32F depth later) | CPU composite texture drawn 1:1, point sampled | Stage 0 |
| 1 `VIEW_LIGHT` | RT_LIGHT (R16F, tactical size, 1.0 = neutral) | shroud, fog, alpha-shape lights, smooth ambient | Stage 3 |
| 2 `VIEW_WORLD` | RT_SCENE + depth | terrain, overlays, buildings, sprites, voxel sprites, shadows, translucency | Stages 3-5 |
| 3 `VIEW_POST` | RT_SCENE | glows, Tiberium haze, cloud/dust, weather, ion tint (later bloom) | Stage 1 |
| 4 `VIEW_PRESCALE` | `_PrescaleTarget` | existing integer magnify | exists |
| 5 `VIEW_PRESENT` | back buffer | existing letterboxed present | exists |

Before Stage 3 only views 0, 3, 4, 5 are populated. The sidebar (`SidebarSurface`) keeps the
CPU upload path into the same frame texture. Clouds/dust move into `VIEW_POST` in Stage 1 so all
post effects share one pipeline at composite resolution (today they blend at window resolution).

### 3.3 Shared GPU services

All live in new bgfx translation units compiled like gputerrain.cpp (`set_source_files_properties`
in code/CMakeLists.txt around lines 172-190, so bgfx headers stay out of the rest of the engine).

- Palette/light lookup:
  - `LightConvertClass` drawer table: texture 256 (index) x (64 bands x N drawers) BGRA8. Each
    cell is the drawer's `IntensityTranslator` 565 value expanded to 8888 with bit replication
    (565 -> 8888 -> 565 round-trips exactly, so lookups stay bit-exact). Rebuilt for a drawer when
    `Apply_Tint` changes it (ion storm, relight events; `Weather_Perf_Relights` counts them).
  - Band remap: 256 (alpha) x 256 (shade row) R8 from `AlphaLightingRemapClass::Buffer`
    (`BUFFER_SIZE = 256*256`, 128 KB as u16, bands fit in R8).
  - House remap: 256 x N R8 rows, one per `ConvertClass::RemapTable` in use (`Set_Remap`).
  - Fragment: `idx2 = remap[row][idx]; band = bandRemap[shade][alpha]; rgb = lut[drawer][band][idx2]`.
    Four dependent point fetches; trivial for the target GPU, fine for integrated.
- Light RT (the GPU AlphaBuffer): R16F at composite size, value `alpha/127` so neutral is 1.0.
  Shapes draw with blend `DST_COLOR * SRC` and source `s/127` (may exceed 1.0, which is why it is
  float and not UNORM). Consumers reconstruct `alpha = clamp(round(L*127), 0, 255)`.
  Known limit: the CPU floors after every overlapping shape; the GPU does not. Exact for single
  shape coverage (the common shroud case, since `Shroud_Tiles_Are_Disjoint` is proven for the loaded
  art), at most 1 alpha unit off where several shapes overlap, which flips a lighting band on
  rare boundary pixels. Verify `R32F` blend support in `caps->formats` as the alternative.
- Depth RT: D32F, `depth = z16 / 65536.0` (exact in float32), test `LEQUAL`, matching
  `if (*zptr >= pixeldepth)` in isotype.cpp. The fragment shader writes depth: tile Z byte plus
  per-instance base for tiles; per-instance plane from `ZGradients[zgrad]` for sprites (plane
  rows with the fractional stepping `StepNumerator/StepDenominator` of blit.cpp:248-380 evaluated
  with integer maths). The GPU uses absolute world-Y based depth instead of the CPU's ring-buffer
  `ScrollOffset`, so there is no wrap handling; only relative order matters.
- Atlases (R8, point sampled, uploaded once, then incremental):
  tile atlas (+ Z atlas) per theater; SHP atlas per loaded `ShapeSet` frame
  (`Get_Data`, `Get_Rect`, RLE frames decoded at load, one page 4096x4096 per 16 MB); voxel sprite
  pages fed from `VoxelStaticBuffer` entries; SHROUD.SHP / FOG.SHP / alpha-image frames.
- Transient data: bgfx instance data buffers, 16-32 bytes per instance, order-preserving.

### 3.4 Per-feature design

| feature | CPU today | GPU target | notes |
|---|---|---|---|
| Terrain tiles | `Draw_Tile` 48x24 diamonds + extra image, Z bytes, drawer, `TileBrightness` | instanced quads, tile atlas + Z atlas, fragment as 3.3, depth written | phase3 sections 3.1-3.3 apply; instance carries drawer id, shade row, z base. `fog`/`FogColor`/`HalfbrightMask` variants as shader permutations |
| Paletted SHP | `Draw_Shape` -> `Blit_Block`/`RLE_Blit` through `ConvertClass::Blitter_From_Flags` (flags: REMAP, DARKEN, TRANSLUCENT25/50/75, ALPHA, ZGRAD, NOTRANS, CENTER, PREDATOR) | instanced quads, SHP atlas, flags decoded in the shader; remap via 3.3 | PREDATOR (cloak shimmer) samples the scene so far: needs a RT_SCENE copy pass; draw those instances last |
| Depth | `ZBuffer` 16-bit, tile Z bytes + `ZGradStruct` planes | D32F as 3.3 | sprites write depth as well as test it, as the CPU does |
| Voxels | `Techno_Render_Voxel_Object` rasterises into an 8-bit surface (cached per facing/ramp in `VoxelStaticBuffer` when `UseVoxelCache`), then `Blit_Block` with `SHAPE_ZGRAD` | Stage 5a: treat cache entries as sprites (identical to SHP path); uncached ones go to a per-frame dynamic page. Stage 6: GPU voxel rasteriser (instanced slice/DDA) | the CPU already turns voxels into sprites, so 5a is cheap and exact. Shadows (`Techno_Draw_Voxel_Shadow`, `ShadowCast::Draw_RLE`, `SHAPE_DARKEN`) use the same sprite path with a darken flag |
| Shroud and fog | `Draw_Shroud_And_Fog` writes `ShadowFrame`/`FogFrame` (serialised) and stamps SHROUD.SHP/FOG.SHP into the AlphaBuffer | instanced quad per visible cell into RT_LIGHT; frame from the same `Cell_Shadow` calls | The CPU must keep computing and storing `ShadowFrame`/`FogFrame` (saved in games, ROADMAP "Must keep") even when it draws nothing |
| Alpha lights | `AlphaShapeClass::Draw_All` multiplies shapes into the AlphaBuffer | instanced quads into RT_LIGHT | same multiply |
| Lighting | per-cell drawers (tint), alpha lights, CPU glows, `_LightingBridge` is a stub | ambient/tint stays in drawers and LUT rows. Radial lights and Tiberium glow become a light accumulation pass | Stage 6 adds clustered point lights; until then parity |
| Glows, haze | `Glow_Draw` (768 glows, screen blend `dst + src*(255-dst)/256`, falloff `(1-d^2)^2`), `TibHaze_Resolve` (quarter-res grid) | instanced ellipse quads in `VIEW_POST`, blend `ONE, INV_SRC_COLOR` (that is exactly the screen formula); haze grid uploaded as a small texture | Stage 1 |
| Weather | `IonStormClass::Weather_Render` (rain, snow, spores, flash) | point-sprite / quad particles in `VIEW_POST`, GPU-local hash for jitter | cheap on CPU today (~0.03M); moves for quality, not speed |
| Clouds, dust | already GPU quads at present time | move into `VIEW_POST` at composite resolution | Stage 1 |
| UI / sidebar | `SidebarSurface`, dialogs, GDI, `Fancy_Text_Print`, lines, rubber band | unchanged through Stage 5. Rubber band, lines, waypoint markers: small CPU RGBA overlay or GPU line quads in Stage 5/6 | text and GDI stay CPU |

### 3.5 Where the sinks go (so Draw_It code stays untouched)

The engine funnels drawing through a few functions; GPU recording hooks in there, not in the
object classes, so side effects of `Draw_It` (selection rectangles in `SelectableObjects`,
`UnitCompositeDirtyRect`, dirty-flag clearing, voxel cache insertion) keep running exactly as now:

- `Draw_Shape` and `Blit_Block` (draw.cpp:78, :196) -> sprite instances.
- `Bit_Blit` / `RLE_Blit` (blit.cpp:201) as the lower choke point for anything that bypasses draw.cpp.
- `IsometricTileTypeClass::Draw_Tile` (isotype.cpp:1749) -> tile instances; `CellClass::Draw_It`
  (cell.cpp:2752) and `Tactical::Render_Tiles` -> `Draw_Tiles` walk (tactical.cpp:1127) already produce the
  cell list in back-to-front order.
- `CellClass::Draw_Shroud_And_Fog` (cell.cpp:2659), `Draw_Shroud_Or_Fog_Shape` (:2077),
  `Draw_Fog_Shape` (:2168), `AlphaShapeClass::Draw_All` -> light instances.
- `TechnoClass::Techno_Blit_Voxel`, `Techno_Render_Voxel_Object`, `Techno_Draw_Voxel_Shadow`
  (techno.cpp:6243-6460) -> voxel sprite instances.
- Raw `Lock()` users (e.g. `Glow_Draw`, `Weather_Render`, lines, `Fill_Rect_Trans`, text) are the
  ones that cannot be captured automatically. They are the "CPU overlay" set, and Stage 2's dirty
  tracking has to treat an unannounced raw lock as full-surface dirty.

## 4. Staged migration

Rules for every stage:

- Ships on its own. The CPU path remains and is selected automatically when the GPU feature
  fails to initialise, the renderer is not D3D12/D3D11/Vulkan with the shaders built, or
  `Spawner_Frame_Checksum()` is active (checksum runs need the CPU frame; ion.cpp:1991 already
  branches on it).
- A finished stage is on by default. There is no user-facing switch (project preference: new
  modern features on by default). A debug-only compare toggle exists for parity work.
- Parity first, speed second. A stage is not switched on until the compare harness (section 5)
  meets its acceptance numbers on the standard scenarios.
- Benchmark batches on the user's PC are requested from the user before each run (project
  preference). Stage 0 defines the scenarios so one request covers a stage.

Overview:

| stage | what moves | CPU path after | default on when |
|---|---|---|---|
| 0 | nothing visible: toolchain, measurement, RT_SCENE, compare harness | all | immediately (no change) |
| 1 | glows, Tiberium haze, clouds/dust, ion tint -> `VIEW_POST` | kept as fallback | compare passes |
| 2 | composite restore + upload become dirty-rect based | full path kept | dirty-tracking audit passes |
| 3 | tile/Z/shroud/light services + GPU terrain and light in shadow mode | reference | shadow compare passes (no gain yet) |
| 4 | SHP/voxel-sprite/shadow/translucency instances in shadow mode | reference | shadow compare passes (no gain yet) |
| 5 | flip: GPU world becomes the composite; CPU rasterisers only for UI/raw-lock overlay | reference + fallback | full-frame parity over the benchmark saves |
| 6 | point lights, HDR, bloom, soft shadows, smooth zoom, GPU voxels, UI | n/a | each feature independently |

Why 3 and 4 are shadow-mode stages rather than separate wins: the CPU objects blend against the
terrain pixels that are already in the composite (translucent shapes, voxel shadows
`SHAPE_DARKEN`, cloak `SHAPE_PREDATOR` all read the destination), and they read the CPU
AlphaBuffer and DepthBuffer. If terrain moved alone, objects would have to render into an RGBA
overlay with premultiplied alpha, a darken plane and no way to express PREDATOR, and that needs
new blitters for a 32-bit surface format (`DSurface::PrimaryColorMode` is always 565 today).
That hybrid (phase3 milestone 4) is possible but is the highest-risk part of the old plan and
only pays off on pan/relight frames. Decision: build terrain and sprites on the GPU in shadow
mode, prove parity separately, then flip once (Stage 5). If Stage 0's scroll scenario shows
pan-frame cost is the real pain, the hybrid can be pulled forward as optional Stage 3x with its
limits (no PREDATOR/translucency over GPU terrain until Stage 4) written into the acceptance
criteria.

### Stage 0 - foundation (about 1 week)

- Goal: measure the right things, add the compare harness, give the backend a composite-resolution
  render target and a shader toolchain that works in the 32-bit tree.
- Files: bench.hh, bench.cpp (names), gscreen.cpp (BENCH line, :546-562), tactical.cpp
  (:2248-2632 glow split), bgfxbackend.cpp/.h (views, RT_SCENE, GPU timers, readback),
  video.cpp (no change expected), code/CMakeLists.txt (shader headers), new
  `modernization/tools/build_shaders.ps1`, new `code/shaders/generated/`.
- Gain: none. Risk: renumbering views and the extra 1:1 pass (<0.2 ms GPU). Parity: RT_SCENE
  equals the uploaded frame bit for bit (0 differing pixels at 4K).
- Full task list in section 9.1.

### Stage 1 - GPU post layer: glows, haze, clouds, ion tint (1-2 weeks)

- Goal: remove the CPU pixel work of `BENCH_GLOW` (7.5-9 ms in the latest log) by drawing glows
  and Tiberium haze on the GPU at composite resolution, after the CPU composite and before the
  window scale, in the same place the cloud overlay already works.
- Files: tactical.cpp (glow block :2244-2632, `Glow_Draw`, `TibHaze_*`), new gpupost.h/.cpp and
  shaders `vs_glow/fs_glow/fs_haze`, bgfxbackend.cpp/.h (`Backend_Set_Glows`, hold/lapse like
  `Backend_Hold_Cloud_Overlay`), video.cpp (`Video_Set_Glows`, sidebar x-offset like
  `Video_Set_Cloud_Overlay`), ion.cpp (flash/tint if it is a full-screen CPU fill).
- Expected gain: the pixel-pass part of `BENCH_GLOW`; the Tiberium scan and glow list build stay
  on the CPU. Projection 5-8 ms of the 7.5-9 ms, to be confirmed by the Stage 0 gather/pixels split.
  Fields: `glow` (down to the gather share), `gscreen`, wall-clock frame time. GPU cost of the
  glow quads: far under 0.5 ms.
- Risks: (1) ordering. CPU glows blend before `Draw_Screen_Text`, the tab banner, `Buttons`,
  `Session.Messages`, tooltips; the GPU layer lands after all of them inside the tactical rect.
  The cloud overlay already has this property; glows are low-contrast screen blends, so text gets
  marginally brighter. Accepted; revisit when UI moves (Stage 6). (2) 565 quantisation: the CPU
  computes on masked channels (`(p>>8)&0xF8`, no bit replication) and stores 565; the GPU blends
  on replicated 8888. Expect at most one 565 LSB difference. (3) held frames: when the menu is up
  and the tactical view is not re-rendered, the last glow set must persist, as `_CloudHeld` does.
- Parity: composite-resolution compare (section 5) on the glow scenes (night, Tiberium fields,
  firestorm walls, sonic waves, muzzle flashes). Acceptance: 100% of pixels within 1 LSB per channel
  in the 565 domain, at least 98% identical, nothing differing outside glow footprints; haze
  looser (2 LSB) since it is a soft veil.
- Full task list in section 9.2.

### Stage 2 - dirty-rect composite and partial upload (1-2 weeks)

- Goal: stop copying and uploading 16.6 MB per frame. After Stage 1 the composite only changes
  where objects, animations and particles are. Restore only last frame's touched rectangles from
  `TileSurface` (tactical.cpp:2171-2181 currently blits the whole `TacticalRect` every frame) and
  upload only the union of last and current frame's touched rectangles (`Backend_Update_Rect`
  called per rect). Pan frames and any raw-lock frame remain full.
- Files: tactical.cpp (foreground pass), blit.cpp / draw.cpp (record destination rects when the
  destination is `CompositeSurface`), dsurface.cpp/h (`Lock` callers that write raw: mark full
  unless the caller declares a rect), video.cpp (`Video_Present_Playfield`: per-rect update),
  bgfxbackend.cpp (`Backend_Update_Rect` batching). Existing seeds: `UnitCompositeDirtyRect`,
  `Register_Dirty_Area`, `DirtyAreas`, `CellRedraw`.
- Expected gain: most of the `blit` field's upload and the restore memcpy, projection 2.5-4 ms of
  4.2-4.9 ms. After Stage 1 + 2 the steady-state frame in this scene projects to roughly 4-8 ms
  (from 14-16 ms), i.e. CPU-bound near 120-250 FPS, before any scroll or battle scenario.
- Risks: stale pixels (ghosting) when a writer is missed. Mitigation: debug mode rebuilds the full
  composite every Nth frame and compares hashes (detects any missed rectangle), raw locks default
  to full-dirty, rect merge falls back to full above ~40% coverage. This stage is byte-identical
  by construction, so parity is a plain checksum compare against the Stage 0 golden logs.

### Stage 3 - GPU services, terrain, shroud and light in shadow mode (4-6 weeks)

- Goal: build and validate the GPU atlases, LUTs, light RT, depth RT and the terrain/shroud
  passes against the CPU, with no change to what is displayed.
- Files: new gpuscene.h/.cpp (instance structs, services), gpuatlas.cpp, shaders `vs/fs_tile`,
  `fs_light`; gputerrain.* is absorbed (its M1 pipeline, quad layout and uniforms are reused);
  isotype.cpp (record tile instances at the `Draw_Tile` boundary), cell.cpp
  (`Draw_Shroud_And_Fog`: also emit light instances, same `ShadowFrame`/`FogFrame` writes),
  alphashp.cpp, tactical.cpp (cell walk `Render_Tiles`, `Render_Shroud`), bgfxbackend.cpp.
- Gain: none displayed. Debug cost only. This stage retires the three phase3 unknowns: atlas
  size per theater, LUT exactness, light RT precision.
- Risks: the largest are light-RT float precision (3.3), `Draw_Tile` variants (fog, depth-only,
  `draw_extra`, `cell_variation`), and theater/relight invalidation of LUTs.
- Parity: terrain-only compare (objects off): at least 99.9% pixels identical, max 1 LSB (phase3
  M2); shroud compare at least 99.5% identical (M3, tightened because the LUT path is exact); pan
  across the three theaters; relight and ion-storm frames.
- Optional 3x (pull forward only if scroll data demands): present GPU terrain+shroud with a CPU
  object overlay (phase3 M4). Deliberately not the default path.

### Stage 4 - GPU sprites, voxel sprites, shadows, translucency in shadow mode (4-6 weeks)

- Goal: all of `BENCH_OBJECTS` as instances, with the order, depth and lighting semantics of
  section 3.
- Files: draw.cpp, blit.cpp (sinks), techno.cpp (`Techno_Blit_Voxel` and friends), unit.cpp,
  infantry.cpp, aircraft.cpp, building.cpp, overlay.cpp, terrain.cpp, anim.cpp, particle.cpp
  (only as needed by what bypasses the sinks), convert.cpp (blitter-flag decode into shader
  flags), new gpusprite.cpp and shaders, stbuffer.* (read voxel cache entries).
- Gain: none displayed yet.
- Risks: breadth (many flag combinations: `SHAPE_REMAP`, `DARKEN`, `TRANSLUCENT25/50/75`,
  `NOTRANS`, `GHOST`, `ALPHA`, `ZGRAD`, `PREDATOR`), sub-pixel quirks of RLE shapes, cloak shimmer
  needing a scene copy, `IsCompositingToEightBitSurface` units (an 8-bit compositing path exists
  in `TechnoClass::Draw_Voxel`). Sprites that never go through the sinks stay in the CPU overlay set.
- Parity: object compare (terrain on GPU or CPU, whichever is the reference for that run),
  per-flag unit test scene (one object per flag combination), 600-frame benchmark save.

### Stage 5 - the flip (3-4 weeks)

- Goal: the tactical composite is produced by `VIEW_WORLD`; CPU rasterises only the overlay set
  (lines, rubber band, text, anything that took a raw lock) into a small RGBA overlay or
  draws it directly into the sidebar-style CPU surface that composes on top.
- Files: tactical.cpp (`Render`: skip CPU tile/object rasterisation when GPU world is active but
  still run the draw walk; `TileSurface` and the CPU `DepthBuffer`/`AlphaBuffer` are no longer
  needed for display), gscreen.cpp, video.cpp, bgfxbackend.cpp, display.cpp (buffer sizing).
- Gain (projection, not measured): `objects`, `cell`, `shroud`, tile restore, and the upload all
  collapse to draw-list building plus a few instance uploads. Target CPU render time below 2 ms
  per frame in the benchmark battle scene and pan frames no heavier than idle ones. Fields:
  `gscreen`, `objects`, `cell`, `shroud`, `fullredraw`, `dirtyrebuild`, wall-clock p50/p99.
- Risks: whole-frame parity, memory in the 32-bit address space (section 7), regressions only
  visible in long games (relight, theater change, resolution change `Video_Set_Mode`).
- Parity: at least 99.5% identical pixels over the 600-frame benchmark save with the explicit
  cases from phase3 (units on cliffs, bridges, buildings behind ramps), plus checksum runs
  still pass on the CPU path.

### Stage 6 - what the architecture buys (open ended, each item standalone)

See section 8. Each item is a new shader or pass; none requires another migration.

## 5. Verifying pixel parity

- Reference: the CPU path keeps rendering. The composite is already hashed per simulated frame
  (`Log_Frame_Checksum`, gscreen.cpp:92, FNV-1a, only under `Spawner_Frame_Checksum()`), which
  gives golden CPU checksums per scenario that detect CPU-side regressions independent of the GPU.
- Compare mode (debug only): render both paths for the same frame, read back RT_SCENE with
  `bgfx::blit` into a `READ_BACK` texture and `bgfx::readTexture`, quantise BGRA8 to 565 with the
  same expansion as `Build_Convert_Table` (bgfxbackend.cpp), and compare with the CPU
  `CompositeSurface` over `TacticalRect`. Log: percent identical, max channel error in 565
  LSBs, bounding box of differences, and dump a diff image on failure. Read-back is asynchronous
  (data is valid after the returned frame number), so the compare is a frame behind; store the CPU
  composite for that frame (or compare in a paused/replayed frame).
- Scenarios (Stage 0 fixes them; the user is asked before each benchmark batch):
  A idle with Tiberium fields at night; B 60 s scroll sweep covering all three theaters; C large
  battle (voxels, anims, particles); D ion storm and weather relight; E shroud reveal; F
  cloak/predator and translucent cases; G Classic 1999 visual mode.
- Exactness classes: LUT-based paths (terrain, sprites, shroud) target bit-exact. Blended
  post paths (glow, haze, weather) target 1 LSB in the 565 domain. Anything smoother than the
  CPU (planned modern features) is out of scope for parity and is introduced in Stage 6 only.
- Classic 1999 mode keeps nearest sampling and the exact path; it never shows modern-only
  effects, so Stage 1 does not touch it.
- Fault injection: forcing a shader or texture creation failure must leave the CPU path on
  screen with identical output and no crash (phase3 section 7 rule, kept).

## 6. Determinism: rendering must never affect simulation

Rules (they restate `determinism_netcode_save_audit.md` section 4 for GPU work):

1. One-way data flow. The GPU path consumes copies of sim state (positions, frames, cell
   lighting, shroud frames) and returns nothing to the simulation. No `bgfx::readTexture` result,
   depth value, occlusion query or timer feeds any game decision, selection, picking or AI.
   Selection and picking stay geometric (`SelectableObjects`, `Pixel_To_Coord`), registered by the
   unchanged `Draw_It` side effects.
2. State written by render code that is serialised must keep being written, identically:
   `CellClass::ShadowFrame` and `FogFrame` (`Serialize`, cell.cpp:4566; set in
   `Draw_Shroud_And_Fog`). A GPU shroud path must still call `Cell_Shadow` and store both.
   Add a debug assertion that the stored values equal the CPU path's on compare frames.
3. No sim RNG in render code. Visual jitter uses `Sim_Random_*` or a GPU-local hash seeded
   from the render frame; never `Random_Pick`/`Percent_Chance`. Do not construct `AnimClass` from
   render or UI code.
4. No ordering by pointer. GPU instance order comes from submission order or `Fetch_ID()`,
   never pointer-keyed container iteration; draw order changes pixels and must be reproducible.
5. Time. Use `Frame` plus `RenderInterp::Alpha()` for animation as the cloud code does; never
   wall-clock timers inside anything that affects sim state. Wall-clock is allowed only for
   BENCH and pacing (existing `Video_Present_If_Dirty`).
6. Floating point: GPU math never touches `/fp:precise` sim code. CPU float used to build
   instances (e.g. cloud UVs) stays render-only.
7. Frame pacing: `GameSpeed=0` ties sim advance to render rate (ROADMAP). Faster rendering
   therefore changes wall-clock sim speed, not sim results; cap `GameSpeed` for benchmarks so
   per-frame comparisons are made over the same sim frames.
8. Verification: run the multiplayer sync checks (`tests/syncrec`, `tests/desync`) and a
   checksummed bench save with the GPU path on; sync CRCs must be unchanged, and the CPU
   checksum logs must match the pre-GPU golden logs.

## 7. Shader toolchain and build changes (32-bit)

Facts from the tree: OpenTS must configure as Win32 (`CMakeLists.txt:6` is a FATAL_ERROR
otherwise); MSVC 19.30+ with `/arch:SSE2 /fp:precise`; static CRT; `/LARGEADDRESSAWARE`
(code/CMakeLists.txt:328); bgfx is built as a static library inside this Win32 tree from the
`thirdparty/bgfx.cmake` submodule with `BGFX_BUILD_TOOLS OFF`. The existing `OPENTS_GPU_SHADERS`
option (code/CMakeLists.txt:194-268) already drives shaderc to produce
`dxbc/`, `dxil/` and `spirv/` `.bin.h` headers for the prototype, but no shaderc.exe exists on
the machine. The SDK's `dxcompiler.dll` exists for x86, x64 and arm64.

Decisions:

1. Do not build shaderc inside the Win32 tree. shaderc is a host tool; its bitness is irrelevant
   to the game, and building bgfx's tools (bimg encoders, ASTC, spirv-tools) in the game tree adds
   build time and the same clang-cl/popcnt workarounds already needed for `bimg`.
2. Add `modernization/tools/build_shaders.ps1` that configures a separate x64 tree of
   `thirdparty/bgfx.cmake` with the tools target for shaderc enabled (confirm the exact bgfx.cmake
   option name; `BGFX_BUILD_TOOLS_SHADER` is the expected one), builds `shaderc`, copies
   `dxcompiler.dll` (and `dxil.dll` for signing, verify) beside it, and compiles every `.sc` under
   `code/shaders` for `s_5_0` (D3D11), `s_6_0` (D3D12) and `spirv` (Vulkan), writing the headers to
   `code/shaders/generated/<profile>/NAME.sc.bin.h`. The generated headers are committed, like
   the imgui ones already included by bgfxbackend.cpp. A normal build then needs no shaderc and
   CI gets no new dependency; shader authors run the script.
3. In code/CMakeLists.txt, make the shader headers an include directory of the bgfx
   translation units unconditionally and keep the `OPENTS_GPU_SHADERS` branch as the developer
   route that regenerates. Drop `OPENTS_GPU_TERRAIN` as a compile-time gate for new work; each
   feature uses a runtime availability flag (`GpuPost_Is_Available()` etc.) so a missing shader
   or failed device falls back to the CPU path.
4. Shader model: `s_6_0` is sufficient for everything planned (no wave intrinsics). D3D12 loads
   DXIL only in this bgfx revision (embedded_shader.h), so every shader must exist as DXIL;
   DXBC is for the D3D11 fallback, SPIR-V for Vulkan. A shader missing for the running backend
   must make the feature report unavailable, never crash (as `Create_Program` in gputerrain.cpp
   already does).
5. Varying/attribute conventions: reuse `varying_gputerrain.def.sc` style; one varying file per
   feature. Depth writing uses `gl_FragDepth`; confirm shaderc maps it to `SV_Depth` for DXIL.

32-bit implications, each with a concrete guard:

- Address space. A 32-bit process has 2 GB of virtual address space, 4 GB with
  `/LARGEADDRESSAWARE` on 64-bit Windows. CPU surfaces at 4K are already large: composite, tile
  surface, depth and alpha buffers are about 16.6 MB each (about 66 MB), plus the voxel cache,
  shape data and bgfx/driver mappings (upload heaps and descriptor heaps are in-process). GPU
  textures live in VRAM, but upload staging and any CPU shadow copies are in-process. Budget:
  new GPU services must keep at most about 64 MB of CPU-side staging resident; build atlases from
  temporary buffers and free them; never keep a CPU copy of an atlas. Add available-virtual-memory
  logging (`GlobalMemoryStatusEx().ullAvailVirtual`) to the BENCH line in Stage 0 so a leak or a
  fragmentation trend shows up in logs.
- D3D12 works from a 32-bit process on Windows 10+ and is already what the game runs on (log
  above), so no new constraint exists for the API itself. Features that are optional or
  driver-dependent (R16F/R32F blending, depth-writing performance) are checked through
  `bgfx::getCaps()->formats` at init and degrade to unavailable.
- No 64-bit intrinsics or `long long`-heavy hot loops in new CPU-side list building (the Win32
  target has no 64-bit popcnt/bitscan; the bimg workaround in thirdparty/CMakeLists.txt is the
  precedent). `Glow_Draw` already uses 64-bit intermediates; the GPU port removes them.
- GPU-facing structs: explicit packing and `static_assert(sizeof(...))`, fixed-width types,
  because the same struct layout is read by shaders and written by 32-bit code.
- Debugging tools: the D3D12 debug layer needs the "Graphics Tools" optional Windows feature;
  RenderDoc and PIX support for 32-bit D3D12 processes should be checked on the machine in
  Stage 0 (unverified here). bgfx's own stats and the Stage 0 GPU timers are the fallback.
- VRAM estimate at 4K for the finished design: RT_SCENE 33 MB, D32F 33 MB, RT_LIGHT 17 MB (R16F),
  tile atlas + Z atlas 32 MB, SHP atlases roughly 64-128 MB, voxel pages 32-64 MB, LUTs <2 MB:
  about 250-350 MB. Fine for the target card; reduce the SHP/voxel pages (eviction by theater) if
  integrated GPUs are ever a goal.

## 8. What gets easier afterwards

All of these need the world to be GPU-rendered (Stage 5) and are then new shaders or passes, not
migrations.

- HDR glows: make RT_SCENE RGBA16F (or R11G11B10F), accumulate glows additively with real
  intensities instead of the 565 screen blend, tone-map at present. Removes banding and the
  565-masked-channel quirks noted in Stage 1.
- Bloom and lens effects: a downsample/blur chain on the HDR scene; Tiberium and weapons bloom
  naturally.
- Soft shadows: voxel and building shadows are already separate flattened sprites
  (`ShadowCast::Params_For`, `SHAPE_DARKEN`); on the GPU they render into a shadow plane that is
  blurred with a penumbra instead of hard-darkening terrain.
- Real point lights: replace per-cell drawer tints and the stub `_LightingBridge` with an
  accumulation pass (clustered or simple tiled) feeding the light RT; `Glow_Make` sources
  (Tiberium, muzzle flashes, firestorm, sonic waves, `dlight`) become light instances. Negative
  lights for stealth darkness become possible.
- Smooth zoom and sub-pixel scrolling: today the cached `TileSurface` is valid only for
  whole-pixel pans at 1:1 (tactical.cpp:1897 comment). A GPU world re-renders every frame with an
  arbitrary view scale and offset; the pixel-art present filter already exists for integer
  magnification.
- Higher resolution voxels: instead of the CPU's 8-bit software rasteriser feeding a cache, render
  voxel models at 2-4x resolution on the GPU (instanced slices or DDA) with VXL normals, then
  downsample or show crisp at high zoom.
- Resolution independence: no 16.6 MB surfaces tied to `TacticalRect`; ultra-wide and 8K stop
  being proportional CPU costs (a 4K frame at 20 FPS today is a memory-bandwidth story).
- Smooth animation: `RenderInterp` already interpolates sim positions; a GPU world can draw them at
  the display rate without the cache fighting sub-pixel movement.
- Weather and particles at quality: thousands of rain/snow/spore particles for free.

## 9. Task lists for the first two stages

These are written for an engineer agent. Do not run the game; ask the user to run each benchmark
batch and paste or point to the resulting `Debug\DEBUG_*.LOG`. Build with
`modernization/build_and_report.ps1` (Release, Win32). Keep each numbered step a separate commit.

### 9.1 Stage 0 - foundation

1. Read `modernization/ROADMAP.md`, `phase1_design.md`, `phase3_gpu_design.md` and this file.
   Confirm the log format in `C:\Westwood\SUN\Debug\DEBUG_11-11-2026_08-51-40.LOG` and that the
   BENCH line is emitted every 128 frames (gscreen.cpp:538-566).
2. Define the scenarios (A-G in section 5) and ask the user to record the baseline set: BENCH
   logs plus checksum logs (`Spawner_Frame_Checksum()` mode) for each. Store the logs under
   `modernization/baselines/<date>/`. Add the key numbers to a table in this file.
3. bench.hh: append new ids before `BENCH_COUNT`: `BENCH_GLOW_GATHER`, `BENCH_GLOW_PIXELS`,
   `BENCH_PRESENT_UPLOAD`, `BENCH_PRESENT_SUBMIT`. Each id is its own `Benchmark` object, so they
   may nest inside `BENCH_GLOW` and `BENCH_BLIT_DISPLAY` (only same-id Begin/End must not nest).
   Update the name table if bench.cpp keeps one (check).
4. tactical.cpp (glow block, about 2248-2632): wrap the Tiberium scan/glow list build in
   `BENCH_GLOW_GATHER` and the `TibHaze_Resolve` + `Glow_Draw` loop (about 2607-2625) in
   `BENCH_GLOW_PIXELS`. Also split the haze: time `TibHaze_Splat` calls separately if cheap to do,
   since splatting is CPU work that Stage 1 also moves.
5. bgfxbackend.cpp: time `Backend_Update_Rect` into `BENCH_PRESENT_UPLOAD` and
   `Backend_Submit_Present` up to `bgfx::frame()` into `BENCH_PRESENT_SUBMIT`.
6. gscreen.cpp: append (never reorder) new fields to the BENCH `DebugString`: the four new
   values, a wall-clock frame time (QueryPerformanceCounter between successive
   `GScreenClass::Render` calls; mean and p99 over the 128-frame window), and available virtual
   address space. Existing log parsers must keep working.
7. GPU timers: in `Backend_Init`, enable bgfx profiling (`bgfx::setDebug(BGFX_DEBUG_PROFILER)`;
   verify the flag name and overhead in this bgfx revision), name views with `bgfx::setViewName`,
   and after `bgfx::frame()` read `bgfx::getStats()` (`gpuTimeBegin/End`, `gpuTimerFreq`,
   `viewStats[i].gpuTimeElapsed`). Append `gpu=<ms>` to the BENCH line.
8. Shader toolchain: write `modernization/tools/build_shaders.ps1` (section 7), run it for the
   existing `vs/fs_gputerrain.sc` as a smoke test, commit generated headers under
   `code/shaders/generated/`, adjust code/CMakeLists.txt so those headers are always on the
   include path. Verify the Release build succeeds without shaderc and without
   `-DOPENTS_GPU_SHADERS=ON`.
9. bgfxbackend.cpp: introduce `RT_SCENE` (BGRA8 framebuffer, composite size, created in
   `Backend_Set_Frame_Size`, destroyed with the frame texture) and the view layout of section 3.2
   (`VIEW_SCENE_UPLOAD = 0`, `VIEW_POST = 3`, `VIEW_PRESCALE = 4`, `VIEW_PRESENT = 5`). Draw
   `_FrameTexture` into RT_SCENE 1:1 with point sampling; make the prescale and present quads
   sample `bgfx::getTexture(RT_SCENE)` instead of `_FrameTexture`. Handle `originBottomLeft`
   (`flipv`) for the new source. Move `Submit_Cloud_Overlay` into `VIEW_POST` with 1:1 frame
   coordinates (destx/desty 0, dest size = frame size).
10. Add `gpucompare.h/.cpp` (bgfx TU): `GpuCompare_Request()`, a `bgfx::blit` into a
    `BGFX_TEXTURE_READ_BACK | BGFX_TEXTURE_BLIT_DST` texture, `bgfx::readTexture`, conversion
    to 565 via the same math as `Build_Convert_Table`, and a compare against
    `CompositeSurface` over `TacticalRect` (account for the sidebar x-offset as
    `Video_Present_Playfield` does). Report percent identical, max 565-LSB error, bounding box,
    and write a diff image to `Debug\` on request. Debug-only trigger (an INI key in the debug
    section, off in normal play); no gameplay effect.
11. Acceptance: with no feature enabled, a compare run reports 0 differing pixels at 4K for
    scenarios A, C and G; the BENCH fields appear in the log; `gpu` is under 1 ms; Release build
    clean; frame checksums (CPU path) unchanged versus the step 2 baseline.

### 9.2 Stage 1 - GPU post layer (glows and Tiberium haze, clouds/dust, ion tint)

1. Read tactical.cpp: glow structs and `Glow_Make`/`Glow_Draw` (lines 112-290), the haze code
   (lines 296-595: `TibHaze_Begin/Splat/Resolve/Discard`), the foreground glow block
   (about 2244-2632), and `IonStormClass::Weather_Render` plus the flash/tint code in ion.cpp
   (about 1985 onward). Decide from the Stage 0 split whether weather and ion flash are worth
   moving now (default: leave weather on the CPU, move only a full-screen flash or tint if it is
   a full-surface CPU fill).
2. Define the hand-off in new `gpupost.h` (no bgfx types), mirroring how gputerrain.h is written:
   - `struct GpuGlow { int16_t X, Y; int16_t Radius; uint8_t Red, Green, Blue, pad; }` taken from
     `TacticalGlow` after `Glow_Make` (values are 0..255 already scaled by strength).
   - `struct GpuHazeSource { int32_t AbsX, AbsY; uint8_t Species; uint16_t Weight; }`, the
     arguments of `TibHaze_Splat` (not the accumulated grid; the GPU does the splat).
   - `struct GpuHazeParams { int BaseX, BaseY, OriginX, OriginY, Peak; }` from `TibHaze_Begin`.
   - `GpuPost_Init/Shutdown/Is_Available`, `GpuPost_Begin_Frame(clip, offset)`,
     `GpuPost_Add_Glows`, `GpuPost_Add_Haze`, `GpuPost_Submit(view)`, hold/lapse like
     `Backend_Hold_Cloud_Overlay`.
3. Add `Backend_Set_Glows(...)` and `Backend_Set_Haze(...)` to bgfxbackend.h/.cpp and
   `Video_Set_Glows(...)` to video.h/.cpp (same pattern and same sidebar-left `mapx` offset as
   `Video_Set_Cloud_Overlay`). Copy the arrays before returning; the tactical code reuses them
   next frame.
4. Shaders in `code/shaders/` (`vs_glow.sc`, `fs_glow.sc`, `vs_haze.sc`, `fs_haze_splat.sc`,
   `fs_haze_resolve.sc`), compile with the Stage 0 script:
   - Glow: one instanced quad per glow covering `[X-rx, X+rx] x [Y-ry, Y+ry]`, `ry = max(1, rx/2)`.
     Fragment replicates `Glow_Draw` in integer arithmetic: `kx = (256<<16)/(rx*rx)`,
     `ky = (256<<16)/(ry*ry)`, `d2 = (dy*dy*ky + dx*dx*kx) >> 16`, discard when `d2 >= 256` or
     outside the integer ellipse span (`_EllipseSpan`, derived from `sqrt(1 - dy^2/ry^2)`), weight
     `w = ((256-d2)^2) >> 8`, source `((Red*w)>>8)/255` per channel. Blend `ONE, INV_SRC_COLOR`,
     which equals `dst + src*(1-dst)`, the CPU's `(dst + src*(255-dst)/256)`.
   - Haze: accumulation target RGBA16F at quarter resolution (one sample per 4x4 composite
     pixels), additive blend, one instanced quad per source covering the 25x13 sample kernel
     (`TIBHAZE_RX/RY = 12/6`), kernel value `(1-d2)^2*256` (computed analytically, matching
     `Kernel[][]`), accumulate `kernel*weight/256` into the species channel (3 species map to 3
     channels). Resolve pass: total weight -> level `peak*(1-exp(-t/260))` (the `Lut`, `TIBHAZE_KNEE
     = 260`, clamp to 2047), species colour mix `TibHaze_Color`, bilinear upsample in hardware,
     screen blend into RT_SCENE inside the clip. Keep the world-anchored sample grid
     (`BaseX/BaseY` multiples of 4) so the haze does not shimmer while scrolling.
5. tactical.cpp: when `GpuPost_Is_Available()` and not `Spawner_Frame_Checksum()`, replace the
   `TibHaze_Resolve` + `Glow_Draw` pixel pass with `GpuPost_Add_*` calls; call `TibHaze_Splat`'s
   hand-off in place of the CPU splat. The CPU path stays, selected by the condition above.
   Keep `_GlowCount`, `Glow_Make` and the Tiberium scan unchanged so both paths consume the same
   lists. Ensure `TibHaze_Discard` semantics (composite not drawable) are mirrored for the GPU path.
6. Clouds and dust: already handled in Stage 0 step 9; verify the image is unchanged apart from
   resampling at composite instead of window resolution.
7. Lifetime: a glow set must survive presents with no tactical render (menus, pauses) and lapse
   when the view is replaced, exactly like `_CloudFreshPresents` / `_CloudHeld`. Unit-test by pausing
   with the menu open: the glow does not vanish and does not double-apply.
8. Compare and tune with the Stage 0 harness on scenarios A (Tiberium, night), C, D, F. Accept:
   100% of pixels within 1 LSB per channel in the 565 domain (2 LSB in haze-only regions), at least
   98% identical, no differences outside glow/haze footprints, none at all in a daytime scene with
   no glows. Fix systematic LSB drift by reproducing the CPU's masked-channel arithmetic in the
   shader (`r8 = (p>>8)&0xF8`) when the source is the replicated 8888 of RT_SCENE; if it cannot be
   made to meet the bar, quantise the glow result to the 565 grid in the shader.
9. Check CPU-only fallbacks: force `GpuPost_Init` to fail; confirm identical output to Stage 0;
   run with the Vulkan and D3D11 backends if shaders exist for them (else the feature reports
   unavailable).
10. Ask the user to run the benchmark scenarios; record `glow`, `glow_pixels`, `gscreen`, `gpu`,
    wall-clock mean/p99, in this file. Expected: `glow_pixels` near 0, `glow` equal to the gather
    cost, `gscreen` down by roughly 5-8 ms at 4K in scenario A.
11. Default on in Modern HD. Classic 1999 mode is unaffected (glows are modern-lighting only).
    Run `tests/syncrec` / `tests/desync` equivalents and a checksum run; sync CRCs and CPU checksum
    logs must be unchanged.

### 9.3 Stage 2 outline (next, not yet a task list)

Start with an audit of every writer to `CompositeSurface` during `DRAW_PASS_FOREGROUND`: grep for
`Lock()` on the composite (`Glow_Draw` is gone after Stage 1; `Weather_Render`, text, lines,
`Fill_Rect_Trans`, `Draw_Depth_Antialiased_Line`, GDI `GetDC`), then add destination-rect
recording in `Bit_Blit`, `RLE_Blit`, `DSurface` fill/line/text helpers, and "unknown writer =>
full" for the rest. The fallback sentinel and the periodic full-rebuild compare are the safety net.

## 10. Effort and recommended order

Estimates are engineer-agent working days, including parity work but not user turnaround for
benchmark batches. Ranges widen with unknowns that Stage 0 resolves.

| stage | days | gain (projection) | depends on |
|---|---|---|---|
| 0 foundation | 4-6 | none; enables everything and the real baseline | none |
| 1 post layer | 7-10 | 5-8 ms of 14-16 ms in scenario A | 0 |
| 2 dirty-rect composite | 6-9 | 2.5-4 ms (restore + upload) | 0, better after 1 |
| 3 GPU services + terrain + light (shadow mode) | 20-30 | none displayed | 0 |
| 4 GPU sprites, voxel sprites, shadows (shadow mode) | 20-30 | none displayed | 3 |
| 5 the flip | 12-18 | most of tactical + objects + upload; pan frames as cheap as idle | 3, 4 |
| 6 modern features | 5-15 each | quality, not speed | 5 |

Recommended path: Stage 0, then Stage 1, then Stage 2. Together about 17-25 days for a projected
steady-state frame of 4-8 ms instead of 14-16 ms in the measured scene, with low risk and byte-
or near-identical output. Then decide Stage 3/4 using Stage 0's scroll and battle scenarios: if
pan frames dominate, consider the optional hybrid 3x; if objects dominate in battles, prioritise
Stage 4's sprite path. The flip (Stage 5) is where the architecture pays off structurally and
where the remaining risk concentrates, so it is deliberately last and gated on measured parity.

## 11. Open items and what this plan did not verify

- The TSC frequency and the BENCH decomposition (section 1.3): resolved by Stage 0's wall-clock
  frame time and finer fields.
- No scroll, battle or ion-storm benchmark was available in the latest logs; the plan's stage
  ordering for 3 and 4 is provisional until they exist.
- R16F/R32F framebuffer blending and `gl_FragDepth` mapping on D3D12 in this bgfx revision are
  assumed from API knowledge, not exercised. Stage 3 begins with a capability spike.
- DXIL signing in shaderc (`dxil.dll` next to `dxcompiler.dll`), the exact bgfx.cmake option that
  builds shaderc, and RenderDoc/PIX with a 32-bit D3D12 process are unverified.
- `ion.cpp` flash/tint, `CellClass::Draw_It` (cell.cpp:2752), sidebar and dialog repaint
  interplay (`Heal_Dialog_Controls`, `_dialog_count`) and the 8-bit unit compositing path
  (`IsCompositingToEightBitSurface`) were not read in depth; Stages 1, 2 and 4 each start by
  reading them.
- `audit_graphics_performance.md` and the `rhi_framegraph` subsystem make performance claims
  that the code does not support (ROADMAP). Nothing in this plan relies on them.


## 12. Status log

### 2026-11-13 (evening): where the stages stand in code

| stage | in the tree | measured? |
|---|---|---|
| 0 | gpucompare.cpp/.h, RT_SCENE, view layout, build_shaders.ps1, BENCH fields | no golden logs recorded |
| 1 | gpupost.cpp/.h, glow and haze shaders, on by default (`[Video] GpuPost`) | no compare numbers in any log |
| 2 | compositedirty.cpp/.h, per-rect restore and upload | BENCH `crestore_*`/`cupload_*`/`cfull` fields only |
| 3 | gputerrain.cpp/.h, tile/Z/light atlases, palette LUT, light RT, terrain compare | never: `CompareInterval` was 0 in every log, so no `[GPUTERRAIN_COMPARE]` line exists |
| 4 | first slice: gpusprite.cpp/.h, sprite shaders, sinks in draw.cpp (see below) | not yet |

Two corrections to Stage 3 as it was left:

- The shadow pass ran on every present whenever the pass was available, although nothing but
  the compare reads its targets. At 4K that cost 130 to 300 ms per present (2 to 3 FPS). It now
  runs only while `[Debug] CompareInterval` is above zero (`Shadow_Pass_Wanted` in gputerrain.cpp),
  and then only on the frames a compare reads, so a compare run plays at normal speed with one
  heavy frame per interval. Why the pass itself is that expensive is still open.
  Logs after the change: 300 to 464 FPS, GPU time 0.25 to 3 ms.
- Terrain and light batches bound the transient vertex buffer with a start vertex while their
  indices were already absolute, so every batch after the first was offset twice. Both now bind
  the whole buffer. Not yet confirmed by a compare run.

### Stage 4, slice 1 (built 2026-11-13, shadow mode, unmeasured)

What it does, only while `CompareInterval` is above zero:

- `Draw_Shape` records every paletted shape drawn into the tactical view (composite or tile
  layer), in draw order: frame, drawer, house remap, clip window, flags, height offset, z
  gradient, intensity. `Blit_Block` (voxel sprites) is counted only.
- gpusprite.cpp draws the records as quads into the terrain pass's world target, in a new view
  `VIEW_OBJECTS` between `VIEW_WORLD` and the post views: one R8 atlas page (4096 x 4096) of
  decoded frames (RLE decoded on first use), a 128-slot colour table keyed by (drawer, remap)
  with 64 lit rows and the unlit row, the terrain pass's light target and band remap for
  `SHAPE_ALPHA`, depth from the CPU's own row stepping (first and last row exact, linear between),
  `z < buffer` test, depth write only with `SHAPE_ZWRITE`, one alpha blend for opaque,
  25/50/75 translucent and darken.
- On a compare frame the whole screen is redrawn (so objects cached in the tile layer are
  recorded), the finished CPU composite is kept, the world target is read back after the sprites,
  and a `[GPUSPRITE_COMPARE]` line reports: counts by kind, pixels under drawn sprites (exact and
  within 1 LSB), pixels touched by things this slice does not draw, and the rest.
- The terrain compare still sees terrain only: its copy is taken at the start of `VIEW_OBJECTS`.

Not in this slice (counted in the log line, left to the CPU): `SHAPE_PREDATOR`, the alpha
buffer writers (`ALPHA_WRITE`, `ALPHA_WRITE_MULT`, `ALPHA_BLEND`), `ZERO_ALPHA`/`NONZERO_ALPHA`,
per-pixel z-shapes (drawn with gradient depth instead), true-colour TC32 frames (drawn from the
8-bit frame), voxel sprites and voxel shadows, anything drawn by raw lock (lines, text, bars).

Known inexact points to check against the first compare: the band remap texture is built for
the last terrain drawer's level count, not per sprite drawer; non-ground z gradients are
interpolated between exact end rows; the remap+alpha+zwrite CPU blitter reads one alpha value for
the whole row (a CPU quirk the GPU does not copy).

Next for Stage 4: one compare run on a skirmish map with `[Debug] CompareInterval=120` in
SUN.INI (ask the user first), fix what the numbers show, then voxel sprites and shadows through
the `Blit_Block` sink, then z-shapes, then predator.


### Numbering note (2026-11-13)

The working list used with Gemini numbers its items differently from this plan: its item 4 is
this plan's Stage 1 (GPU Tiberium haze and transient glows). That item is complete in the tree
and live in the deployed build (`GpuPost=1` in every log since it landed). Checked against the
CPU code on 2026-11-13:

- `fs_glow.sc` against `Glow_Draw`: same radius clamp (96), ellipse span, fixed-point `d2`,
  falloff `(256 - d2)^2 >> 8`, per-channel `>> 8`, screen blend. The GPU blends on replicated
  8-bit channels and divides by 255 where the CPU masks to 565 and shifts by 8, so up to one
  565 step of difference is expected; `d2` is computed in 32-bit floats, exact below 2^24.
- `fs_haze_splat.sc` against `TibHaze_Splat`: same 12 x 6 kernel, rounding and weight shift.
  The RGBA16F target holds whole numbers exactly only up to 2048 per species, where the CPU
  grid is 16-bit; above that the level is already saturated, only the species mix can drift.
- `fs_haze_resolve.sc` against `TibHaze_Resolve`: same curve (knee 260, 2047 cap), species
  colours, level shift and 4 x 4 bilinear upsample, same last-row and last-column cut-off.
- tactical.cpp falls back to the CPU pixel pass when `Video_Gpu_Post_Available()` is false;
  `[Video] GpuPost` is read in video.cpp with a default of yes and is not written to SUN.INI.

No `GpuCompare` figures exist for it yet (`CompareInterval` has been 0 in every run).

Correction, same evening: that list was Gemini's report for Stages 0 and 1 only (its section 4
is Stage 1). Stage 2 (compositedirty, 19:48) and Stage 3 (gputerrain and the light shaders,
20:45 to 21:05) were written after that report, so the plan's Stage 4 is the next stage and the
sprite slice above is the right continuation. "Verified" in that report means the shaders and
the Release build compiled and ctest passed 17 of 17; no pixel-parity run was made for any stage.

Stage 2 observation from the BENCH lines: in most runs 48 to 117 of every 128 frames fall back
to a full restore and upload (`cfull`), with about 14 MB restored per frame; one run (22:40)
stayed at 1 of 128 and under 1 MB. So the dirty-rect path is in but often not taking effect.
Not investigated yet.

### Open items as of 2026-11-13 22:58

1. No stage has a parity figure. One play session with `[Debug] CompareInterval` set (1000 is a
   sensible value: at uncapped skirmish speed 120 would hitch several times a second) gives
   `[GPUTERRAIN_COMPARE]` and `[GPUSPRITE_COMPARE]` lines for Stages 3 and 4. The user has not
   yet agreed to that run.
2. Stage 4 still to build after the numbers: voxel sprites and voxel shadows (`Blit_Block` passes
   a ready-made blitter, so the flags have to be carried from `Techno_Blit_Voxel`), per-pixel
   z-shapes, predator, true-colour TC32 frames.
3. Stage 2 falls back to a full restore and upload on most frames in most runs (`cfull`).
4. Why the Stage 3 pass costs 130 to 300 ms a frame at 4K is unknown; it matters before Stage 5.
5. The optional `OPENTS_GPU_SHADERS` CMake path does not list the gpusprite shaders; with it on,
   the sprite pass reports itself unavailable. The default path (precompiled headers) is wired.
6. Nothing from this evening's GPU work is committed: gputerrain.cpp/.h gate and batch fix,
   gpusprite.cpp/.h and shaders, sinks in draw.cpp, gscreen.cpp, tactical.cpp, bgfxbackend.cpp.


### Stage 2 investigation: why cfull stays high (2026-11-13, late evening)

Found (from code and the BENCH logs; the game was not run):

- Units: the BENCH benchmarks count TSC/16 ticks, not ns. A full 15 MB restore costs about 0.1 to 0.3 ms on this PC (tile and composite surfaces fit in cache), so full-versus-partial barely shows in `gscreen`/`tactical`. In the same run (22-49) windows with cfull=128 had gscreen 270-350k, windows with cfull=0 had 252-290k; `submit` per present was higher with partial uploads (1.9M against 0.7-1.0M). The plan's 2.5-4 ms gain projection does not hold here; partial uploads must be measured for their own cost before Stage 2 is called a win.
- cfull counts renders, not sim frames (window = 128 sim frames, so values above 128 happen, e.g. 188).
- Full-fallback triggers in the code: (1) unannounced Lock or GetDC on CompositeSurface or TileSurface (DSurface::Lock/GetDC call CompositeDirty_Force_Full_Surface unless inside CompositeDirtyKnownLockScope); it costs two full frames (this upload and next restore+upload); (2) Tactical::Render calling CompositeDirty_Notify_Full_Tactical on pan, fullredraw, first render; (3) CompositeDirty_Reset: GScreenClass::Render on a complete redraw, Video_Set_Playfield_Present(false) and Video_Present (any present that is not the playfield path: dialogs, screen shake, zoom), mode change; (4) dirty tiles above 40% of the tactical tiles (single full rect), or more than 256 rects; (5) composite and tile surface of different size.
- Definite missed announcement: tc_engine_glue.cpp Tc32_Try_Draw_Shape called surface.Lock() with no scope, so every TC32 sprite (E1.TC32 is live next to Game.exe, so every minigunner) forced the composite full each frame it was on screen. Fixed (scope added; Bit_Blit marks the clipped rectangle).
- Checked and fine (announced and marked): blit.cpp, isotype.cpp, dsurface.cpp/xsurface.cpp line, text, ellipse and blit paths, actionline.cpp (mark rectangle covers every written pixel, including the shadow offset), combatfx.cpp (all three primitives marked), ion.cpp weather and spores, partsys.cpp, wave.cpp, hoverfx.cpp, cloak.cpp, aircraft.cpp, wwfont.cpp, tactical.cpp glows. Not on the composite: voxel cache fills (own surfaces), abuffer/zbuffer.
- From the logs: in 22-49 and 22-52 the constant cfull=128 windows have idle `shroud` cost (no pan), fullredraw=0, relight=0, so they are not scrolling and not a fullredraw; the ~21 per 128 pattern (22-45) is one full render in six. Which of the triggers above it was cannot be told from the logs, so compositedirty.cpp now logs it.
- Not fixed, inherent: pan frames, full redraws, relights, non-playfield presents, ion-storm flash (whole tactical mark), many large dirty marks (CPU ground glows at night, heavy rain) above the 40% coverage threshold.

Changed: compositedirty.cpp/.h (per-cause counters; one `BENCH cfull_cause ...` line before each BENCH gscreen line whenever the window had full restores, plus `BENCH cfull_rawlock ...` lines with module-relative return addresses of unannounced Lock callers, up to 8, best effort; Force_Composite_Grids early-outs when already full), tc_engine_glue.cpp (announced lock), code/CMakeLists.txt (OPENTS_GPU_SHADERS: vs_gpusprite/fs_gpusprite jobs and sources, gpusprite.cpp include dir and OPENTS_GPU_SHADERS_AVAILABLE).

Unverified: that the TC32 fix removes the full frames (needs one run with infantry on screen and the new cfull_cause line); the caller addresses in cfull_rawlock (x86 FPO may skip frames); the CMake optional path was not configured or built.


### Stage 4, slice 2 (2026-11-13, 23:30, built, never run)

Built to ERRORS:0 with the shaders rebuilt; the pass has still never executed (no run with
`CompareInterval` above zero). Files: code/gpusprite.cpp/.h, shaders vs/fs_gpusprite.sc and
varying_gpusprite.def.sc, sinks in code/draw.cpp (Draw_Shape, its TC32 branch, Blit_Block) and
one sink plus the gpusprite.h include in code/techno.cpp (Techno_Blit_Voxel).

Found against the CPU (convert.cpp, blitblit.h, rlerle.h, blit.cpp, xsurface.cpp), fixed:

- Blitter choice: RLE and uncompressed sets differ. RLE never draws index 0 (NOTRANS is the
  transparent blitter there) and has no zero/nonzero-alpha or alpha-writer blitters; for
  uncompressed shapes NOTRANS draws index 0 only without depth flags. Zero/nonzero alpha only
  exists for uncompressed 50/75 without z or alpha. A decoder now mirrors both trees.
- Depth rounding: slice 1 used the fixed scroll 0x8000 inside the `(z / ratio) * ratio` and
  `LineIncrement` rounding, but the CPU rounds the value built from the depth buffer's real
  `ScrollOffset`, so sprites could be one off. Now computed with `DepthBuffer->Get_Scroll()` and
  `Bounds`, then shifted into the terrain's domain.
- RLE_Blit starts a non-ground gradient at the unclipped bottom (`zy` from the clipped top),
  Bit_Blit at the clipped bottom; slice 1 used the clipped one for both. RLE_Blit with a z-shape
  does not step at all (constant z, less the signed z-shape byte per pixel).
- Rows: the stepping is now evaluated exactly per row in the shader
  (`z0 + wrap * floor((f0 + r * den) / num)`) instead of interpolating between end rows.
- Band table: the CPU blitters use the AlphaLightingRemap table for their own drawer's level
  count. The sprite pass now builds its own tables per level count (8 held).
- The uncompressed remap + alpha + z-write blitter never advances its alpha pointer: the whole
  row is lit with the alpha under its first clipped pixel. Reproduced.
- Blending: slice 1 used one SRC_ALPHA blend, which is up to one 565 step off and cannot floor
  per channel. The shader now returns the floored source term of each blitter and the blend is
  ONE / INV_SRC_ALPHA with destination factors 127/255 (50%, darken), 63/255 (25), 191/255 (75).
  Worked through on paper: 50% and darken come out exact for any destination, 25 exact over
  bit-replicated destinations (all opaque draws), 75 can be up to two 565 steps off because
  `3 * floor(d / 4)` cannot be expressed as a blend factor. This assumes the blender works in
  float and converts to UNORM8 by rounding to nearest; not checked on the hardware.
- Depth ties: the terrain writes `base / 65535 + byte / 65535` as a float sum, which can land an
  ulp away from `z / 65535`; sprites now write `(z + 0.25) / 65535` so `z < buffer` ties fail as
  on the CPU.
- `SHAPE_WIN_REL` is not read anywhere in Draw_Shape or the blitters (coordinates are always
  window relative); `SHAPE_CENTER` is applied by Draw_Shape before the sink, so both are right.
  Clipping follows Blit_Clip: against the window's size only, not the surface.
- Atlas page and colour tables are refilled on every compare frame (no stale shape-set pointers
  or relit drawers); recording now only happens on frames that are multiples of the interval.

Added:

- Voxels and voxel shadows. Blit_Block (uncached voxel objects, voxel shadows, voxel bullets,
  vanim) records through `GpuSprite_Record_Bit_Blit`: the ready-made blitter is matched back to
  the first flag set that makes the same drawer return the same blitter object, and the source
  pixels are copied at record time into a per-frame pixel arena (24 MB cap, freed after the
  submit) and placed in the frame's atlas page. Techno_Blit_Voxel (cached entries, which go
  straight to RLE_Blit and were not even counted before) records through `GpuSprite_Record_Rle`,
  decoding the entry at record time. Shadows use the same path with darken.
  There is no `ShadowCast::Draw_RLE` in this tree; voxel shadows are Techno_Render_Voxel_Shadow
  (Blit_Block) and cached ones via Techno_Blit_Voxel.
- Per-pixel z-shapes for RLE frames: the z frame is uploaded raw (as Draw_Shape wraps it in a
  BSurface) and read at `(zpoint.y + y) * zw + zpoint.x + x`. Z frames that are themselves RLE
  are refused and counted (`zsrc`).
- PREDATOR / Warp: Bit_Blit never passes a warp offset (default 0) and RLE_Blit passes 0; the
  predator offset callers compute goes into the unused last argument. So the Warp blitters
  draw exactly as the plain translucent z-read ones and are drawn that way (counted as
  `predator`). No scene copy is needed for parity. The optical camouflage of MODERN_HD
  (StealthEngineClass::Render_Optical_Camouflage) is a raw-lock writer and is not recorded.
- Zero/nonzero alpha (placement cursor in cell.cpp, tactical.cpp grid): tested against the
  light target. Alpha writers (`ALPHA_WRITE`, `ALPHA_WRITE_MULT`, `ALPHA_BLEND`): no caller in
  the engine reaches them through a sink (only dropship.cpp takes the ALPHA_BLEND blitter
  directly, outside the tactical view), so nothing was added to the light pass; they are
  counted as `alpha_writer` if one ever appears.
- TC32 frames: marked as their own kind after Tc32_Try_Draw_Shape succeeds; they are still
  drawn from the 8-bit frame (so later depth tests see their z) but both the 8-bit and the TC32
  rectangles are kept out of the sprite parity figure.
- `[GPUSPRITE_COMPARE]` now reports records per kind (shp, shp_rle, block, voxel_rle, tc32),
  drawn features, each not-drawn reason, the sprite-pixel parity overall and per kind, kept-out
  pixels and the rest.

Still not covered or unverified:

- Units composed on the 8-bit surface (`IsCompositingToEightBitSurface`) are copied to the
  screen by direct Bit_Blit calls in unit.cpp (about lines 2598-2605); unit.cpp is not this
  slice's file. `GpuSprite_Record_Bit_Blit` takes Bit_Blit's own arguments, so one guarded line
  before each of those three calls records them.
- RLE z-shape quirk not copied: when left clipping ends inside a transparent run the CPU's
  z-shape pointer is not advanced by the overshoot, shifting that row's z-shape.
- The light target holds the final alpha buffer; sprites drawn in the tile layer before later
  alpha lights would have seen a different alpha on the CPU. Not checked.
- Whether the CPU depth buffer carries the tile layer's sprite depth into the foreground pass
  exactly as one GPU depth target does. Not checked.
- 128 colour table slots per frame and 16383 sprites per frame; beyond that sprites are counted
  (`table`, `overflow`) and kept out.
- Nothing has been measured. Next is still the user-approved compare run.


### Stage 3 rework: cost and CPU parity of the terrain and light pass (2026-11-13, 23:25)

Code analysis only. The game was not run, so every number here is a count from the code, not a
measurement. Files: gputerrain.cpp/.h, vs/fs_gputerrain.sc, vs/fs_gpulight.sc, both varying defs.
Shaders rebuilt, build ERRORS:0.

Why the pass was expensive (at 3672x2144 the walk visits about 206 x 92 = 18,952 cells):

- Light batches split on every mode change, and a fogged cell emits mode 1 then mode 2, so with
  fog on there were up to two draw calls per cell (tens of thousands), each rebinding the atlas.
- The terrain and light lists stopped at 65,535 vertices (16,383 quads) and silently dropped the
  rest, which is fewer than the cells in view; at 48 + 12 bytes per vertex/index the terrain alone
  was about 3.3 MB of transient data per frame.
- The 128-slot drawer table re-uploaded 64 KB per miss and thrashed with more than 128 tile
  drawers in view (one drawer per distinct cell tint; lights create many). Every Apply_Tint
  (including each new drawer's constructor) reset the whole table, so after any tint change every
  drawer in view was uploaded again.
- After a compare frame, every later present re-submitted the same geometry (the "present 134 ms"
  shell frames in DEBUG_13-11-2026_21-20-50.LOG had no Prepare at all). The double-offset batch
  bug fixed earlier tonight also produced triangles between unrelated vertices. Which of these
  dominated the measured 130 ms is not known; nothing has been measured since.

What the pass does now:

- Instanced quads from one static unit quad and two resizable dynamic instance buffers (48 bytes
  per terrain instance, 64 per light instance): nothing is dropped, no transient-buffer limit.
- Draw calls per frame: light 2 (cells' shroud and fog, alpha shapes; the clear is a view clear);
  terrain 1 per run of tiles with the same depth mode. The depth mode cannot move into the
  instance: a tile without Z data neither tests nor writes depth on the CPU, which no depth output
  can express under one depth state. The count is logged as terrain_draws; 1 if every tile in view
  has Z data.
- One RG8 tile atlas (4096 x 4096, index + Z byte in one texel, diamond coverage computed in the
  shader) uploaded once per tile per theater; reset only between frames when a view cannot fit.
- Drawer colour table: 1024 slots (RG8 565, 4096 x 4096), a slot per drawer for its lifetime.
  Invalidate_Drawers only bumps a generation; a drawer is hashed once after it and re-uploaded
  (32 KB) only if its translator changed. A steady frame uploads no texture data at all.
- Band remap built once per level count (tile drawers all have NUM_INTENSITY_LEVELS = 63).
- Upload per frame: before about 3.3 MB terrain vertices/indices plus light quads plus 64 KB per
  drawer miss; after about 48 B x (tiles + extras) + 64 B x (light cells + alpha shapes), roughly
  1 MB terrain and up to 1.2 MB light at that view, and 0 texture bytes in steady state.
- Submit runs once per prepared frame (_SubmitPending), never on menu or held presents.
- A [GPUTERRAIN_STATS] line per compare frame: tiles, extras, terrain_draws, light cells, alpha
  shapes, instance KB, LUT and atlas uploads/KB, drawers, no_slot, no_atlas, band_mismatch.

Mismatches against the CPU found and fixed:

1. The terrain compare never captured: tactical.cpp calls GpuTerrain_Capture_Cpu_Compare after
   Render_Tiles, before that frame's Prepare, while capture used the prepared view (0 on the frame
   before a compare frame) and returned; tactical.cpp then marked the frame done, so the fallback
   capture never ran either. Capture now takes the view from TacticalRect/TacticalMap.
2. With ShroudFX replacing edges the CPU draws no shroud or fog shape, but the GPU stamped frame 15
   (black) on every unexplored cell. Now nothing, as on the CPU.
3. Tiles were drawn for every In_Radar cell; Draw_Tiles only draws In_Local_Radar cells and leaves
   the black fill elsewhere. Now In_Local_Radar for tiles, In_Radar for shroud.
4. Extra image depth: the CPU tests it exactly when the record has Z data (use_z is cleared for the
   whole call); the GPU keyed it on ExtraZOffset. Fixed; ExtraZOffset 0 with Z data is counted.
5. A cell without a drawer drew with slot 0; Draw_Tile draws nothing. Fixed.
6. Depth was base/65535 + z/65535 in floats, so equal integer depths could compare unequal. Now the
   integer (base + z) mod 65536 is formed in the shader and divided by 65535, the sprite pass's
   encoding.
7. Fog was an unclamped float add (the CPU clamps at 0); now shroud and fog of a cell are one
   instance whose shader applies replace (skip 0xFE) then max(0, v + f - 127) in the CPU's order.
   Exact while Shroud_Tiles_Are_Disjoint holds (it logs when it does not).
8. Alpha shapes multiplied without the CPU's floor. Now blend (ONE, SRC_ALPHA) with a bias of
   (0.5 - 0.5/127)/127 so round(L*127) equals floor(a*s/127): exact for one shape over any value,
   on an R32F light target (now preferred over R16F; on R16F the bias is off).
9. Alpha shapes are placed from DrawRect as Draw_All does, instead of recomputing from the owner.

Still inexact or unverified:

- Overlapping alpha shapes: the CPU floors and clamps at 255 after each one; the GPU carries the
  biased float, so up to 1 alpha unit off where two shapes overlap.
- Smudges are not drawn (masked out of the compare). Tile-layer objects drawn later (overlays,
  terrain objects, tile shadows) are outside this pass by design.
- If only the fallback capture (tactical.cpp after the foreground pass) runs, the CPU alpha buffer
  then includes object alpha writes, so the light figure there is not comparable.
- Draw_Tile's fill, fog/FogColor, HalfbrightMask and depth-only variants are not reproduced; no
  Draw_It call uses them (Wipe_Depth's depth-only stamp only matters for partial redraws).
- The z-buffer ScrollOffset is ignored. A full redraw resets it to 0x8000, so compare frames match;
  on partial frames (Stage 5) the CPU's 16-bit wrap is not reproduced.
- TacticalRect.X is assumed 0 (Draw_It passes an X without it, the shroud pass adds it).
- Not run: shader correctness, R32F blending on the user's GPU, instancing through dynamic vertex
  buffers in bgfx D3D12, and all parity figures. Next step is still one compare run (ask first).


### Stage 5, slice 1: GPU world view switch (2026-11-13, 23:40, built, never run)

A view switch, off by default, that shows the GPU world target in game instead of the CPU
composite inside the tactical view. It is the by-eye check of Stages 3 and 4; it is not the
flip (nothing is measured, so it cannot be the default). Built to ERRORS:0; no shader changed.
The game was not run: nothing below has been seen on screen.

How to use:

- `[Video] GpuWorld=yes` in SUN.INI turns it on at start (read in video.cpp next to `GpuPost`,
  default no, never written back).
- Ctrl+Alt+G toggles it at run time (mainloop.cpp Handle_Keyboard, beside Ctrl+Alt+S). Each
  toggle writes one debug log line: `GPU world view: on ...`, `off (CPU composite)`, or
  `requested, but not active (...)` with the reason. The startup line now ends
  `GpuWorld=<requested>/<active>`. Handle_Keyboard runs before the hotkey table, so a user
  binding on Ctrl+Alt+G would be shadowed.
- It is forced off (requested but not active) while `Spawner_Frame_Checksum()` is on, or when the
  terrain or sprite pass did not initialise. Render-only: the state lives in gputerrain.cpp,
  nothing in it reaches simulation, saves or network sync.

What it does while on (gputerrain.cpp/.h, gpusprite.cpp/.h, gscreen.cpp, tactical.cpp GPU
block, video.cpp/.h, bgfxbackend.cpp/.h, mainloop.cpp):

- The terrain, light and sprite passes run on every frame: `Shadow_Pass_Wanted`,
  `GpuTerrain_Prepare_Tactical` and `GpuSprite_Begin_Frame` accept "view active" as well as
  "compare frame".
- GScreenClass::Render asks for `GS_REDRAW_TACTICAL` on every frame (compare frames keep
  `GS_REDRAW_ALL`), so the tactical map is fully redrawn and objects cached in the tile layer
  (buildings, overlays, terrain objects, smudges, tile shadows) are drawn, and so recorded, every
  frame. This is a known CPU cost of the mode: the whole tactical view is re-rasterised on the
  CPU each frame in addition to the GPU passes. Retaining tile-layer records between full
  redraws was not attempted. The sidebar keeps its own dirty flags.
- tactical.cpp hands the tactical rectangle to `Video_Set_Gpu_World_Rect`, which adds the
  sidebar-on-left x offset exactly as the cloud/shroud overlays do.
- bgfxbackend.cpp: new view `VIEW_WORLD_SHOW` (4) between `VIEW_OBJECTS` and the post views
  (post haze, post, post overlays, prescale, present renumbered to 5..9). `Submit_World_View`
  draws the world colour texture 1:1, point sampled, RGB only, into RT_SCENE over that rectangle,
  flipped when `originBottomLeft`, scissored by `Overlay_Pieces` so dialogs and shell screens
  are not covered. GPU post (glows, haze), the light, cloud and shroud overlays still land on
  top. The sidebar, the tab strip and everything outside the rectangle stay the CPU frame.
  `GpuTerrain_Submit_Shadow` is now called before the scene views are built (it was after the
  present quad); views run in id order, so the shadow passes and their read-back are unchanged.
- The world target is shown only when it holds a finished frame for the view (a Prepare drawn
  with the view on and the sprite recorder running, then submitted), its size equals the
  rectangle, the rectangle was refreshed within the last 3 presents or is held with the clouds
  (in-game menu), the shell backdrop brightness is 1 and the scene target exists. Otherwise the
  present is exactly the CPU frame, as before.

Unchanged: view off with `CompareInterval` above zero behaves as before (same frames drawn,
same compare lines; the `[GPUTERRAIN_STATS]` line is still written on compare frames and,
with the view on, once when the view starts instead of every frame). View off with
`CompareInterval=0`: the added cost is one call returning the requested bool per sink-frame
entry point (Begin_Frame, Prepare, tactical, present) and a few handle/capacity tests.

Memory (32-bit process): the light, world colour and depth targets are created only when the
view or a compare draws a frame, and released (with the terrain instance lists) at the first
Prepare where neither wants them. The sprite pass keeps its record, pixel arena (up to 24 MB),
vertex and parameter scratch from frame to frame while the view is on (no 24 MB reallocation per
frame) and releases all of it at the first frame that does not record. The atlases and colour
tables (tile atlas RG8 4096x4096, drawer LUT RG8 4096x4096, sprite atlas R8 4096x4096, sprite
LUT, parameter texture) are still created at init as before; they are GPU textures, not
process memory, but making them lazy is open.

CPU overlay set: what the GPU view does not show (drawn by raw lock, lines/fills/text, or
outside the sinks; the next slice must composite these over the world target):

- Ground lights: structure and vehicle/infantry head- and taillight glows (`Glow_Draw` by raw
  lock into the composite before the objects, tactical.cpp foreground pass, Modern HD only).
  The transient glows and Tiberium haze are not affected while GpuPost is on (they are GPU post);
  with GpuPost off their CPU pixel pass is also missing.
- `GroundMarkSystem::Render_Ground_Marks` and `Render_Particles` (partsys.cpp, raw lock, soft
  puffs) and particle systems drawn as soft puffs; `ParticleClass::Draw_It` spark pixels
  (`Put_Pixel`). Shape particles go through Draw_Shape and are shown.
- `IonBlastClass::Draw_All` (shock-wave distortion, raw Prep_For_Blit), `WaveClass` sonic and
  laser waves (wave.cpp raw lock), `LaserDrawClass::Draw_All` (anti-aliased depth lines),
  `SpotLightClass::Draw_All` (Classic mode only, raw blit), `CombatFX::Render` (raw lock),
  `IonStormClass::Weather_Render` (rain, snow, spores, flash; raw lock).
- Cloaked-object shimmer (cloak.cpp raw lock), hover effects (hoverfx.cpp raw lock), MODERN_HD
  optical camouflage (StealthEngineClass, raw lock).
- Order/target action lines (actionline.cpp raw lock and `Fill_Rect` end markers), rubber band
  (`Draw_Rect`), radial indicators (`Draw_Ellipse`), building overlay pips and counts drawn as
  `Fill_Rect` plus `Plain_Text_Print` (BuildingClass::Draw_Overlays), group numbers and pip text
  (`Plain_Text_Print` in TechnoClass::Draw_Pips), waypoint and rally numbers
  (`Simple_Text_Print`), the screen text, the visual-mode banner, `Session.Messages` and
  tooltips drawn onto the composite inside the tactical view, the ShroudFX debug rectangles
  (Ctrl+Alt+S), and the debug occupier links/flags.
  Health bars, selection brackets and pips themselves are Draw_Shape calls (PipShapes,
  SelectShapes) and are shown.
- Not drawn or not exact from the Stage 4 list: TC32 true-colour frames (shown from their 8-bit
  frame, so the new E1 art appears as the old sprite), units composed on the 8-bit surface
  (`IsCompositingToEightBitSurface`, direct Bit_Blit in unit.cpp, not recorded), the alpha
  writers, blitters that cannot be matched, RLE-compressed z-shape sources, anything over the
  per-frame caps (16383 drawn sprites, 128 colour-table slots, 24 MB voxel pixels, one 4096
  atlas page).

Unverified (no run of any kind):

- That anything appears at all: the passes have never executed with output on screen, the
  shaders have never run, and no parity figure exists for Stage 3 or 4.
- Placement: rectangle offset with the sidebar on the left, the tab strip, `TacticalRect.X`
  assumed 0 inside the GPU passes, `originBottomLeft` (false on D3D12, so the flip path is
  untested), and the scissor pieces around dialogs.
- Frame cost of the view at 4K: CPU full tactical redraw every frame, the whole sprite atlas and
  colour tables refilled every frame (Reset_Frame_Caches per submit), instance and parameter
  uploads. Stage 3's 130-300 ms per drawn frame was measured before the Stage 3 rework; the
  current cost is unknown. Expect it to be slow; it is a debug view.
- Screen shake and the radar zoom present the visible surface at an offset or scale; the world
  rectangle is placed unshaken and unzoomed (the soft shroud overlay already behaves this way).
- With the view on and `CompareInterval` set, the Stage 1 (`GpuCompare`) capture of RT_SCENE
  includes the world target, so its glow/haze figure is not meaningful then.

Next: the user's look in game (Ctrl+Alt+G on a skirmish map, toggling back and forth), then the
CPU overlay set composited over the world target (a small RGBA overlay of the raw-lock writers,
or GPU lines/quads for the action lines and rubber band), then the compare run when the user
agrees to it.


### GPU world view option (2026-11-13 23:45)

The GPU world view switch is now a row in the options screen: Options > Display > GPU WORLD VIEW (on/off, amber chip EXPERIMENTAL, or NOT ACTIVE when requested but the passes are unavailable). The Ctrl+Alt+G hotkey is removed. The state is kept in Options.GpuWorld and saved to SUN.INI [Video] GpuWorld with the other display options (still read at start-up, default off). The Display section is only on the main-menu options screen; the in-game options hide it. Deployed Game.exe and Game.pdb at 2026-11-13 23:45 (previous exe kept as Game.exe.pre-gpuworld.bak). The by-eye check is still pending.


### GPU world view: making it fast, slice 1 (2026-11-14 00:10, built, never run)

The user's first run with the view on (2026-11-13 23:54): "extremely slow but everything seems
to render correctly". The game was not run for this work; numbers below are from the logs.

Measured (DEBUG_13-11-2026_23-52-17.LOG, GDI1A, view on, GpuWorld=1/1, CompareInterval=0; BENCH
values are per-call means in TSC/16 ticks, about 262,500 per ms on this 4.2 GHz 7950X3D):

| field | view on (4 windows, lines 454/458/466/481) | view off (23-39-55 and 23-31-17, G_CANYON) |
|---|---|---|
| framems / p99ms | 100.2-115.9 / 112-146 | 1.7-2.9 / 4.5-7.7 |
| submit (Backend_Submit_Present incl. bgfx::frame) | 21.1M-21.8M = 80-83 ms | 0.80M-0.99M = 3.1-3.8 ms |
| tactical (incl. shroud) | 1.58M-1.67M = 6.0-6.4 ms | 85k-109k = 0.33-0.42 ms |
| shroud | 1.18M-1.21M = 4.5-4.6 ms | 0.2k-24k |
| objects | 57k-61k = 0.22 ms | 45k-59k |
| upload | 0.6k-10k (makeRef only) | 0.4k-3.6k |
| gpu | 0.47-0.48 ms (one window 25.5) | 0.26-0.62 ms |
| fullredraw / cfull | 128 / 128 | 0 (dirtyrebuild 128) / 128 |

- gscreen and blit cannot be used for the view-on windows: Benchmark keeps a running sum of up to
  256 events in an unsigned int, which wraps once an event takes more than about 64 ms (16.7M
  ticks), and both contain the 80 ms submit. Their 10M-27M values are wrapped.
- Where the time goes: about 80 of the 100 ms is CPU time inside Backend_Submit_Present
  (bgfx runs single-threaded, so bgfx::frame executes the render inline) while the GPU itself
  needs 0.5 ms. The forced full tactical redraw is the second item, about 6 ms (4.5 ms of it the
  full shroud pass). Record and emit are not separately timed.
- Why submit is that expensive (verified by reading, count not measured): gpusprite emptied the
  sprite atlas and the colour tables on every submit (Reset_Frame_Caches), so every distinct
  shape frame on screen and every (drawer, remap) pair was uploaded again on every frame, one
  bgfx::updateTexture2D each (66 KB per colour slot). bgfx's Direct3D 12 renderer
  (thirdparty/bgfx.cmake/bgfx/src/renderer_d3d12.cpp, TextureD3D12::update) creates a new
  committed upload resource, maps it and adds two barriers for every single update. Hundreds of
  those per frame fit the 80 ms; the exact count was not logged (no sprite stats with the view on).
  The terrain pass already uploads nothing in steady state (its [GPUTERRAIN_STATS] line is only
  written when the view starts: 1009-1350 atlas and 120-469 LUT uploads on that first frame).
- Composite upload: cupload 15.5 MB per frame in both modes (cfull=128), the same as view off, so
  part of the 3-4 ms baseline submit, not of the 80 ms.

Changes (files: code/gpusprite.cpp, code/bgfxbackend.cpp/.h, code/video.cpp):

1. Sprite atlas kept across frames (gpusprite.cpp). Images are keyed by content: a 64-bit hash of
   the source bytes (RLE frames hashed compressed, voxel and block images hashed from the pixel
   arena) seeded with width, height and compression. Shape frames have a memo (shape set, frame,
   raw) -> last hash and atlas place; each distinct frame is hashed once per frame, so a shape set
   freed and another loaded at the same address cannot show stale pixels. Only content not seen
   before is uploaded. When the 4096x4096 page is full, it is emptied and the whole frame is
   emitted again from the start (one restart per frame), so a full page never drops a sprite that
   fits an empty page; bgfx applies a frame's texture updates in call order before the views, so
   the abandoned pass's writes are overwritten. Expected: steady-state atlas uploads drop from
   one per distinct frame per frame to the few new images (voxel units turning, new animation
   frames). Estimate: most of the 80 ms submit.
2. Colour table slots kept across frames (gpusprite.cpp). A slot is checked once per frame it is
   used: a quick hash (unlit translator, remap, translator pointers, level count, under 1 KB);
   the lit rows (up to 32 KB) are hashed only when the quick hash changed or a drawer was retinted
   since (GpuSprite_Invalidate bumps a generation; it is called by every Apply_Tint and theater
   invalidation through gputerrain.cpp). Re-uploaded only if the full hash differs. New pairs take
   an empty slot, else the least recently used slot not used by this frame (was: fail when 128
   pairs were seen in one frame, unchanged). Estimate: removes the 66 KB-per-pair uploads every
   frame (part of item 1's 80 ms).
3. The CPU composite is no longer uploaded where the world target covers it (bgfxbackend.cpp,
   video.cpp). While the view is active, Backend_Update_Rect holds its rectangles back to
   Backend_Submit_Present, which first decides (World_View_Pieces, the old Submit_World_View
   checks, run once per present) which pieces the world target is drawn over (tactical rectangle
   minus dialog exclusions; drawn with RGB writes and no blending, so nothing under them shows),
   and uploads the rest. The skipped part is remembered as stale; a present that does not cover
   it (view lapsed, dialog opened, view switched off) uploads it again from the frame source that
   video.cpp (Video_Present_Playfield) and Backend_Present now register. With the view off nothing
   is held back and nothing is stale, so the upload path is exactly as before. Estimate: 1-3 ms of
   the 16 MB per-frame staging copy. The restore of the composite from the tile layer is kept:
   the CPU still draws objects and the overlay set onto it.
4. A [GPUSPRITE_STATS] line every 256 drawn frames while the view is on: records and drawn per
   frame, atlas uploads and KB, LUT uploads, atlas resets, hashed KB per frame, atlas fill,
   cached images. It replaces the guess in "why submit is that expensive" with a count next run.

Not changed, and why:

- The forced full tactical redraw (gscreen.cpp, GS_REDRAW_TACTICAL every frame) is kept. Even
  with the view off the tile layer is partly rebuilt on every frame (dirtyrebuild=128 of 128 in
  both view-off logs; Register_Dirty_Buildings runs whenever buildings are selectable). Retaining
  tile-layer records between full redraws needs, per pixel, exactly the CPU's replacement rule:
  which retained draws survive is decided by the Draw_Tiles regions of DirtyAreas and CellRedraw
  (objects in them are redrawn over pixels they already covered), and on pans by the TileSurface
  blit plus the depth and alpha buffers' ring Pan, which would also shift every retained record's
  position and depth domain. That could be written but not shown exact without a compare run, so
  it was not done. Cost left: about 6 ms per frame (tactical; 4.5 ms of it the full shroud pass).
- CPU rasterisation of tiles and objects is not skipped (this slice's rule).

Checked by reading: bgfx batches texture updates (Context::rendererExecCommands, UpdateTexture)
and sorts them by (texture, side, mip) with bx::radixSort, an LSD radix sort, which is stable, so
updates to one texture keep their call order; all run in the pre-command buffer before any view.

Unverified (no run): every estimate above; the hash and restart logic; the stale-region path
when a dialog opens over the view. BENCH upload now excludes the
held-back copies while the view is on (they run inside submit).

Next slice, to stop CPU rasterisation inside the tactical view while the view is on:

1. Sinks record and then return without blitting (Draw_Shape, Blit_Block, RLE_Blit from
   Techno_Blit_Voxel, Draw_Tile), so Draw_It still runs its side effects (SelectableObjects,
   UnitCompositeDirtyRect, dirty flags). Voxel renders into their 8-bit scratch and cache fills
   must still run (the sprite pass copies their pixels); only the final blit is skipped.
2. The CPU overlay set (listed under Stage 5 slice 1) drawn into a cleared RGBA overlay at tactical
   size, or as GPU lines/quads/text, and composited over the world target; raw-lock writers need
   a target that is not the composite.
3. Readers of composite pixels need GPU versions: cloak shimmer, IonBlast distortion, optical
   camouflage, the ground-light Glow_Draw pass (Modern HD).
4. AlphaBuffer and DepthBuffer writes can stop (the GPU light and depth targets replace them) but
   the objects stay: Compute_Depth reads the depth buffer's scroll and bounds.
5. Composite restore and upload of the tactical rectangle stop entirely; compositedirty must treat
   it as GPU-owned. With rasterisation gone, re-walking the tile layer every frame is only the walk
   and the records, which makes record retention unnecessary.
6. TC32 frames and units composed on the 8-bit surface (unit.cpp Bit_Blit) recorded and drawn,
   then the compare run (CompareInterval) for parity before any of this is on by default.


### True 32-bit colour in the GPU world view (2026-11-14 00:40, built, never run)

The view now draws non-compare frames in true colour (8-bit-per-channel drawer tables from palette x tint x level, lighting band as a float interpolated between level rows, exact blends, TC32 frames from their RGBA sidecar art); compare frames stay in the 565 parity mode with separate per-mode caches. Details, voxel analysis and the ordered plan for the whole game: docs/true_32bit_colour.md.


### GPU world view, Stage 5 slice 2: CPU overlay layer, CPU rasterisation off (2026-11-14, built, never run)

Built to ERRORS:0 (shaders rebuilt, 39 outputs). The game was not launched and no screen was
seen: every visual statement here is by reading the code. View off and compare runs are meant
to be unchanged (see "View off" below).

What it does. A new per-frame flag `GpuSprite_Skip_Cpu` (gpusprite.h, set in
GpuSprite_Begin_Frame) is on when the world view is active, the frame is not a compare frame
(Frame % CompareInterval != 0) and the GPU overlay layer is available
(GpuPost_Overlay_Available: keyed program, weather and glow programs, GpuPost enabled, no shell
backdrop dimming). On such frames:

- The sinks record and return without writing pixels when the GPU shows the draw: Draw_Shape
  (TC32 included: Tc32_Would_Draw_Shape asks the sidecar decision without drawing), Blit_Block,
  the RLE_Blit in Techno_Blit_Voxel, the three Bit_Blit calls of 8-bit-composited units in
  UnitClass (unit.cpp), and Draw_Tile into the tile layer. Record_* now return bool: true for
  any draw into TileSurface (not shown while the view draws the world) and for a composite draw
  whose record is drawable (NotDrawn none) and lies wholly inside TacticalRect. Anything else
  is still drawn by the CPU into the overlay (not-drawn kinds, records over the per-frame caps).
- The composite inside the tactical view is the CPU overlay layer: compositedirty restores it
  by filling the dirty rectangles with the key GPU_WORLD_OVERLAY_KEY = 565 0x0801 (8,0,8)
  instead of copying the tile layer; the first keyed frame keys it all. Tile-layer updates,
  tile raw locks and Notify_Full_Tactical no longer dirty the composite then, so restore and
  upload follow the overlay writers' own marks (Stage 2 tracking).
- bgfxbackend Submit_World_View draws, after the world target and in the same pieces: the GPU
  overlay primitives (gpupost: anti-aliased lines and translucent quads, alpha or additive),
  then the frame texture without key pixels (new shader fs_overlaykey.sc, vs_glow). Uploads are
  no longer held back under the world when keyed. Grade, post glows, light, clouds, weather and
  soft shroud stay on top, as over the CPU composite.
- Leaving the mode (view off, a compare frame, backdrop dimming while frames are rendered) makes
  that frame GS_REDRAW_ALL, so the tile layer and the composite are rebuilt by the CPU.
- A held frame (menu up, no Render) with a dimming backdrop: the world is drawn scaled by the
  brightness and the key also matches its darkened forms (pure black included). Assumes the
  shell darkens the composite toward black; not checked (shellscreen.cpp not read).

Overlay set: how each item reaches the view

| item | how | notes |
|---|---|---|
| order/action lines | GPU line (actionline.cpp Draw_Smooth_Run -> GpuPost_Add_Overlay_Line, alpha) | same coverage rule (half width + 0.5 - distance); dashes become one streak per run of pattern steps; ends fade over about 1 px; drawn under the CPU overlay |
| action line end markers | CPU overlay (Fill_Rect, opaque, keyed) | on top of the lines as before |
| rubber band | CPU overlay (Draw_Rect) | opaque |
| radial indicators | CPU overlay (Draw_Ellipse) | opaque by assumption (xsurface.cpp not read) |
| building pip fills, pip/group text | CPU overlay (Fill_Rect, Plain_Text_Print) | opaque by assumption |
| health bars, pips, selection brackets | GPU sprites (Draw_Shape) | unchanged from slice 1 |
| waypoint and rally lines and numbers | CPU overlay (Draw_Masked_Dashed_Line, Simple_Text_Print) | the "not in shroud" variant is now drawn over the objects too (overlay is above the world) |
| screen text, visual-mode banner, Session.Messages, tooltips, tab buttons | CPU overlay | opaque glyphs keyed; any translucent box drawn with Fill_Rect_Trans becomes a GPU quad under the text; text drawn with GDI anti-aliasing would show key fringes (not checked) |
| Fill_Rect_Trans inside the view | GPU translucent quad (dsurface.cpp) | parts outside the view are still CPU |
| ground lights (Glow_Draw, Modern HD) | GPU: same glow quads and screen blend into the world target before the sprites (GpuPost_Submit_Ground_Glows from GpuSprite_Submit) | units stay above the light as on the CPU |
| transient glows, Tiberium haze | GPU post (Stage 1) | unchanged |
| rain, snow, spores, splashes, flash, grade | GPU post (weather V1-V12) | streak occlusion reads the CPU depth buffer, which no longer holds tiles or sprites: drops are not hidden behind buildings in the view |
| ParticleClass sparks (Put_Pixel) | CPU overlay | opaque; their depth test now always passes (CPU depth not written) |
| particle-system smoke/gas | GPU sprites (Draw_Shape, translucent) | |
| ground marks, soft dust/exhaust puffs (partsys Render_*) | left out (call skipped; read-only loops) | blend into the ground; not yet GPU |
| ion blast distortion | left out (IonBlastClass::Draw_All skipped; drawing only) | reads destination; needs a scene-copy pass |
| sonic and laser waves (WaveClass::Draw_It) | left out (early out; drawing only, checked: no member writes) | sonic reads destination |
| LaserDrawClass beams, detail > 0 | GPU additive line (Draw_Depth_Antialiased_Line, blended channels x intensity, half width 1) | no depth test, not dimmed by the shroud alpha; the Sim_Random_Pick calls in Draw_It still run (simulation random numbers are consumed exactly as before) |
| LaserDraw detail 0, Draw_3D_Line (Draw_Depth_Shaded_Line) | CPU overlay | opaque by assumption (not read); depth test now always passes |
| Draw_Depth_Glow_Line (blight.cpp arcs) | left out (returns early) | brightens destination |
| spotlights (Classic mode) | left out (call skipped) | destination blit |
| CombatFX | left out (pool still advances; pixel pass skipped) | tracers, sparks, rings, smoke; not yet GPU |
| hover ground effect (hoverfx.cpp) | left out (early out; render-only by its own contract) | blends into ground |
| optical camouflage (cloak.cpp via techno.cpp) | left out (not called; read-only by reading) | re-reads the pixels just drawn |
| cloak PREDATOR draws | GPU sprites (drawn as translucent z-read, Stage 4) | |
| debug occupier links/flags, ShroudFX debug rectangles | CPU overlay | |

Side effects checked (by reading, not run):

- Draw_It still runs for every object and cell: SelectableObjects/Add_To_Selectables,
  Add_Buildings_To_Selectable, dirty-flag clearing, Register_Dirty_Buildings, CellRedraw clear.
- UnitCompositeDirtyRect is updated before the skipped blits (techno.cpp Techno_Blit_Voxel,
  Techno_Draw_Voxel, unit.cpp before its Bit_Blit calls).
- Voxel renders into the voxel draw surface and VoxelStaticBuffer.Add cache fills are untouched
  (they read the voxel surface); the 8-bit unit surface is not the composite or tile layer, so
  draws into it are never skipped. Sidebar, cameos, shell screens, radar: their surfaces are
  not CompositeSurface/TileSurface, so Cpu_May_Skip is false for them.
- Shroud and fog: Render_Shroud still runs, so ShadowFrame/FogFrame (saved state) are written
  as before, and the AlphaBuffer is still filled and stamped (sparks, masked lines and the
  shaded line read it).
- DepthBuffer is still filled each full redraw, but tiles and sprites no longer write it.
  Readers left: weather streak occlusion, sparks, Draw_Depth_Shaded_Line, the waves (skipped).
- Simulation random numbers: LaserDrawClass::Draw_It (Sim_Random_Pick) is never skipped; the
  calls left out (ground marks, puffs, ion blast, waves, spotlights, glow lines, hover effect,
  camouflage, CombatFX pixels) were read and use no simulation random numbers. Nothing GPU-side
  is read back.

View off (and compare frames): every change is behind `GpuSprite_Skip_Cpu`,
`_OverlayKeyOn`/`_WorldOverlayKeyed` (false) or a record call that returns false when the flag
is off; World_View_Pieces and Submit_World_View reduce to the old conditions and state. The
TC32 probe only runs on skipped draws. Compare frames: the flag is off, GS_REDRAW_ALL as before.

Cost (estimate, from DEBUG_14-11-2026_00-14-42.LOG, the only view-on run after the upload fixes,
not measured after this change): framems 46-50 ms; tactical mean 3.7-3.9M per call (three
calls a frame, about 42 ms), shroud 2.57M (about 9.8 ms), objects 0.09M, blit 0.94-1.2M, submit
0.9-1.0M, gpu 0.59 ms, crestore 15377 KB and cupload 15500 KB per frame, cfull 128/128.
Expected now: crestore/cupload drop to the overlay's own rectangles (tens to hundreds of KB, the
view-off figure of 1-3 MB is an upper bound), cfull near 0 (one CAUSE_OTHER on entry); the tile
raster, the tile-layer object raster, the TileSurface fill and the sprite raster go. Left on the
CPU each frame: the forced full walk (Draw_It of every cell and object, recording), the shroud
pass (about 9.8 ms in that log, kept for ShadowFrame/FogFrame and the AlphaBuffer), the depth
and alpha fills (2 x 16 MB), GpuTerrain_Prepare and the sprite emit (about 400 KB hashed per
frame). Guess: 15-25 ms per frame, the shroud pass the largest single item. This is still far
from view off (1.5-4 ms), so the view cannot be the default yet.

Unverified: everything on screen (key fringes, line placement, ground glow placement on the
world target, the keyed draw with the sidebar on the left, the dimmed held frame), the cost
estimate, and the ordering of the not-in-shroud waypoint lines.

Still missing before the view can be the default:

1. A run with the view on (BENCH, [GPUSPRITE_STATS], cfull_cause) and the by-eye check of the
   overlay set; then the compare run (CompareInterval) for Stage 3/4 parity.
2. The shroud pass on skip frames: compute ShadowFrame/FogFrame without stamping, and move the
   few AlphaBuffer readers (sparks, masked lines) to cell lookups; likewise stop the depth and
   alpha fills. Record retention so the full walk is not needed every frame.
3. GPU versions of the left-out effects: CombatFX, ground marks and puffs, hover effect (alpha
   and additive quads), ion blast and sonic waves (scene-copy distortion pass), optical
   camouflage, glow lines, spotlights; depth-tested GPU lines for lasers and weather occlusion
   against the GPU depth target.
4. GDI or anti-aliased text, if any, needs its own RGBA layer (key fringes otherwise).
5. Not-drawn sprite kinds (8-bit drawers, unmatched blitters, size-changing blocks, per-frame
   caps) still fall back to the CPU overlay, above the world instead of in depth order.
6. Measure against view off (no game-speed regression is the bar), then the default switch.


### GPU world view: closing the speed gap, slice 1 (2026-11-14, built, never run)

Built to ERRORS:0. The game was not launched; nothing below is measured after the change.

Measured before the change (DEBUG_14-11-2026_01-56-33.LOG, G_CANYON, GpuWorld=1/1,
CompareInterval=0, the only view-on run after slice 2; 02-11-28 also starts GpuWorld=1/1 but
shows fullredraw=0 and view-off costs, so the view was not active in game). Steady windows,
lines 449-463 (BENCH values are per-call means, TSC/16, about 262,500 per ms):

| field | value | per frame |
|---|---|---|
| framems / p99ms | 19.85-20.16 / 21.8-28.3 | |
| gscreen | 5.22M | 19.9 ms (the whole frame) |
| tactical | 1.47M per call, 3 passes | 4.41M = 16.8 ms |
| shroud (inside tactical, once a frame) | 3.24M | 12.3 ms |
| blit (submit 0.78M inside it) | 0.80M | 3.0 ms |
| objects / glow / weather | 10k / 115k / 13k | 0.04 / 0.44 / 0.05 ms |
| crestore_kb / cupload_kb / cfull | 1-2 / 5-7 / 0 | |
| [GPUSPRITE_STATS] | 2081-2110 records, all drawn; 1-5 atlas uploads per 256 frames; 0 LUT uploads; 370 KB hashed per frame | |

So the frame is tactical (84 percent) plus blit/submit (15 percent); inside tactical the full
shroud pass alone is 62 percent of the frame, and the rest of tactical (about 4.5 ms) holds the
two buffer fills, the record walks, GpuTerrain_Prepare and the foreground. Sprite emit and
uploads are already small (the atlas and colour tables are steady).

Changes (code/tactical.cpp GPU-view lines, code/compositedirty.cpp/.h):

1. Shroud pass without stamping (Render_Shroud). On skip frames (GpuSprite_Skip_Cpu) with
   ShroudFX replacing the edges, the full pass passes alpha_is_neutral, so no cell runs
   Clear_Alpha_Tile. Exact by reading: the alpha buffer holds 127 at that point, with ShroudFX
   replacing the edges no cell stamps a shroud or fog shape, Clear_Alpha_Tile writes only 127,
   and the alpha shapes are drawn after all cells. Every cell still runs Draw_Shroud_And_Fog,
   so ShadowFrame and FogFrame are computed and stored exactly as before; AlphaShapeClass
   Draw_All still runs (it refreshes DrawRect, which the GPU light pass reads). With ShroudFX
   off (soft shroud unavailable, observers, checksum runs) nothing changes. Estimate: most of
   the 12.3 ms; left is the walk with two Cell_Shadow calls per cell and Draw_All, guess 2-3 ms.
2. Depth and alpha fills reduced to what was written (Tactical::Render background pass). On a
   skip frame that follows a skip frame:
   - depth: filled 0xFFFF only over the composite restore grid's pending rectangles
     (CompositeDirty_Pending_Restore_Rects, new, read-only; 64 px tiles, superset of every
     composite pixel written since the last restore). On skip frames tiles and sprites record
     and return, so the only depth writers are the CPU overlay draws into the composite, which
     mark the same pixels (blitters, depth lines). Full fill when the grid is full (raw lock,
     reset), oversized, of another size or the last restore was untracked.
   - alpha: filled 127 only over the rectangles the previous frame's alpha shapes can have
     written (frame 0 rect at DrawRect, union DrawRect, clipped to the view; noted right after
     that frame's shroud pass). The other alpha writers are the shroud clears (127 only) and
     ABuffer::Update (127 only); overlay blitters and lines only read it.
   - Both use Fill(value, rect) in buffer pixels, valid because the previous full fill set the
     pan origin to 0 and the scroll to 0x8000 and no pan has happened since. The state is
     forgotten on any frame that is not a skip frame, a first render, a background pass that is
     not a full redraw, ShroudFX not replacing the edges, or a different buffer object; the next
     frame then fills in full. Content, origin and scroll afterwards equal the full fill's.
   Estimate: about 2-3 ms (2 x 15.7 MB memset) down to the overlay's own tiles (crestore 1-3 KB
   per frame in the log) and a few light shapes.

Not done, and why:

- Retention instead of the forced full tactical redraw (task item a). Terrain and light: the
  GPU pass already walks the cells itself in GpuTerrain_Prepare_Tactical, independent of the CPU
  walk; caching it per cell needs a signal for TileBrightness and Drawer changes, which are
  written in cell.cpp (lighting recalculation, Init_Drawer, around lines 4780-4930) without a
  redraw flag the GPU pass can see (GpuTerrain_Invalidate_Drawers covers Apply_Tint only), so
  that class is still re-walked every frame. Tile-layer objects (buildings, overlays, terrain
  objects, smudges, tile shadows): retained records would have to be cut where the CPU repaints
  tiles; for pan strips and DirtyAreas that is the rectangle, but for CellRedraw cells
  Draw_Tiles(Cell, region) repaints only some cells' diamonds inside Cell_Redraw_Region, and
  Render_Tile_Shadows / Render_Overlays / Render_Buildings use different regions per cell, so a
  rectangle cut is not exact and a per-pixel cut needs the tile coverage. Retained records also
  keep ShapeSet, drawer and remap pointers alive across frames (a freed shape set or drawer
  would be read), which needs an invalidation on drawer deletion that does not exist. So the
  forced full redraw stays; its remaining cost after this slice is the walk, recording,
  Cell_Shadow x2 per cell and Prepare (guess 3-5 ms together).
- Sprite emit and uploads (item d): already steady (0 LUT uploads, a few atlas uploads per 256
  frames). The 370 KB hashed per frame is the stale-shape guard (a freed shape set at the same
  address); dropping it is not safe. Persistent instance buffers were not attempted.

Found while reading: Shroud_Tiles_Are_Disjoint (tactical.cpp) is defined but never called, and
the full-redraw shroud pass passes alpha_is_neutral = false, so the Phase 1 (S1) skip of the
clears is off in normal play too. With ShroudFX replacing the edges the skip is exact in view
off as well (same argument as item 1); left unchanged here because normal play must not change.

View off: every new path is behind GpuSprite_Skip_Cpu (false): Render_Shroud passes false as
before, both fills run as before, and the only additions are a pointer clear per tactical pass
and one store in the foreground restore (compositedirty). Compare frames are not skip frames
and keep the full fills, full shroud and full redraw. Nothing is read back into simulation;
ShadowFrame and FogFrame are written by the same calls as before.

Expected with the view on (estimate, unmeasured): 7-10 ms a frame (was 20), against 1.5-5 ms
with the view off. Next: a view-on run for the new BENCH figures (shroud, tactical), then decide
on Cell_Shadow cost and the retention design above.


### GPU world view: GPU versions of the left-out effects (2026-11-14, built, never run)

Built to ERRORS:0 (shaders rebuilt, 51 outputs). The game was not launched and no screen was seen:
everything below is by reading the code. View off and compare frames are meant to be unchanged:
every new path is behind `GpuPost_Fx_Recording()` (= `GpuSprite_Skip_Cpu`, the fx program
exists), and the CPU code paths are kept textually as they were (only wrapped in `if (!gpu)`).

How it works (gpupost.cpp/.h, shaders vs_worldfx.sc, fs_worldfx.sc, fs_worldfx_map.sc):

- Effect writers record the same shapes they rasterise on the CPU (soft ellipse with the
  (1 - d^2)^n falloff, ring band, 1 px outline, anti-aliased line with an opacity ramp, and two
  map shapes read from the CPU's own 8-bit maps) into three ordered lists, in tactical-view
  pixels, at 8 bits per channel. Blends: alpha, screen (the CPU's "additive" Fx_Put), add, and
  gain (dst * (1 + c)). Lists are cleared by `GpuPost_Begin_Overlay_Frame` (gscreen.cpp).
- GROUND list: drawn into the world target in the sprite view before the sprites, after the
  ground glows (from `GpuPost_Submit_Ground_Glows`, which the sprite pass already calls once per
  drawn frame). WORLD list: drawn into the same view after the sprites
  (`GpuPost_Submit_World_Fx`, called by bgfxbackend.cpp right after `GpuTerrain_Submit_Shadow`;
  nothing when the sprite pass drew nothing this present). Both are therefore part of the world
  and take the weather grade, clouds, dust and flash. LIGHT list: drawn on the scene in
  `Submit_World_Interface` before the interface sprite layer, after every weather operation and
  the glows, every present: never graded. The soft shroud still comes last.
- Depth: shapes recorded with a z use the world target's D32F through the hardware test (no depth
  texture is sampled): vs_worldfx writes clip z = (z + 0.25) / 65535 with DEPTH_TEST_LESS, the
  fs_gpusprite.sc convention, so a tie fails as the CPU's strict "z < buffer" does. CPU depth
  values move into the terrain pass's domain as gpusprite.cpp Compute_Depth does
  (`GpuPost_Fx_Depth_From_Cpu`; the effects below that need it compute the same form inline).
- Scene copy: one BGRA8 texture of the view's size, created only when a displacement is recorded,
  filled by a `bgfx::blit` from the world colour target in the sprite view (bgfx runs a view's
  blits before its draws, so the copy holds the terrain only, as the CPU ion blast, drawn before
  the objects, sees it). Only the bounding box of the displace quads (+16 px) is copied. Released
  after 240 drawn frames without a displacement.
- Maps: the spot light ramps (74 x 256x128) and the ion blast displacement frames
  (80 x 256x128) are uploaded once each, when first used in the view, as 2048x1280 R8 atlases
  (2.5 MB GPU memory each). No per-frame texture upload.
- Call sites: tactical.cpp skips Render_Ground_Marks, IonBlastClass::Draw_All,
  Render_Particles and SpotLightClass::Draw_All on these frames (not edited, another session
  owns it). They are called instead from the top of `CombatFX::Render` (runs every rendered
  frame) with LogicalSurface set to the composite; each records at most once per frame
  (`GpuPost_Fx_Serial`), so if tactical.cpp later drops its `if (!GpuSprite_Skip_Cpu)` wrappers
  nothing doubles.

Per effect:

| effect | status | how it is drawn in the view | list / graded | depth test |
|---|---|---|---|---|
| CombatFX smoke, dust, water mist | done | soft ellipse (1 - d^2)^2, alpha blend; same radius, fade, pass order, pixel budget | WORLD, graded | none (CPU has none) |
| CombatFX impact flashes, glows | done | soft ellipse, screen blend | WORLD, graded | none |
| CombatFX shockwave / ripple rings | done | ring band on d^2 (inner 150/256), screen | WORLD, graded | none |
| CombatFX sparks, embers, water drops | done | 1 px AA line tail to head, opacity 1/4 to 1, screen (sparks) or alpha (drops) | WORLD, graded | none |
| CombatFX tracers, missile exhaust glows, lobbed-shell cores | done | streak + soft ellipse, screen | LIGHT, not graded (after weather and glows, under health bars) | none |
| track and footprint marks | done | 1 px AA line(s), the "thick" edge pixel as a second line at 5/8, 33 px cap kept | GROUND, graded | none |
| rotor-wash rings, water ripples | done | 1 px ellipse outline plus the row below at half | GROUND, graded | none |
| dust / exhaust puffs (visual puffs) | done | soft ellipse (1 - d^2)^2, alpha, ry = (4r+2)/5 | WORLD, graded | none |
| hover ground effect | done | blob (power 1 or 2) and ring on d, alpha, strength applied, 565 components widened | GROUND (under every sprite, see below), graded | none |
| building search light beams (blight.cpp depth glow lines) | done | 1 px line, gain dst * (1 + s/256), s = 75 - 6 * stage (clamped at 0) | WORLD, graded | yes: zstart..zend plus row term, as Draw_Depth_Glow_Line |
| spot light discs (SpotLightClass::Draw_It: building lights, particle-system lights, Classic Draw_All) | done | the CPU's own ramp surface through a gain blend, same 255x127 window and index table | WORLD, graded | none |
| ion blast distortion | done | the CPU's own displacement frame: pixels with a positive spiral index are replaced from the scene copy at (x, 2y) of the index's point, if inside the view | GROUND (before the sprites), graded | yes: draw_z per row as the CPU |
| sonic wave, laser wave (wave.cpp) | not done | still left out (early out) | | |
| cloak shimmer, MODERN_HD optical camouflage | not done | still left out | | |
| ParticleClass spark pixels, Draw_Depth_Shaded_Line | unchanged | CPU overlay, depth test always passes (CPU depth not written by tiles/sprites) | | no |
| weather drops, puffs | unchanged | the weather layer is on the scene target, which has no depth; still tested against the CPU depth buffer | | no (see "Not done") |

Simulation random numbers: CombatFX uses its own xorshift `_Rng` (render-only), advanced the same
way in both paths (only the drawing differs). Render_Ground_Marks, Render_Particles,
HoverFX::Draw_Ground_Effect (hash of slot/cycle/seed), BuildingLightClass::Draw_It (beam part;
Sweep_Stage only reads positions), SpotLightClass::Draw_It and IonBlastClass::Draw_It/Draw_All
use no random numbers at all (read). The particle-system spawning code in partsys.cpp uses
Scen->RandomNumber / Random_Double, but in AI/spawn paths that are unchanged and run in both
modes. LaserDrawClass::Draw_It's Sim_Random_Pick calls are untouched (laser.cpp not edited).

Differences from the CPU look, by reading (not design changes; the user may want to know):

- 8 bits per channel and exact (unquantised) falloffs; lines are anti-aliased instead of
  Bresenham dots (same 1 px width and opacity).
- The hover effect and the ground marks go under every sprite; on the CPU the hover patch is drawn
  just before its own unit, so it also covered objects drawn earlier in the same frame.
- The ion blast reads a copy of the terrain only; on the CPU it warped the composite in place,
  which already held the tile-layer objects (buildings, overlays, terrain objects) and ground
  glows and marks. Pixels whose fetch lands on a building now fetch the terrain under it.
- Search light beams: a negative glow strength (stage above 12) would darken on the CPU; the GPU
  clamps it to no change (a UNORM target cannot take a negative source factor). Not expected
  within the movement radius (stage up to 10).
- The world list is drawn after every sprite, so a beam or puff the CPU drew before a later
  object is now over that object where it passes the depth test (beams) or always (puffs, CombatFX
  particles, which the CPU drew after the objects anyway).
- The spot light ramp blit uses Brighten_Color_565 (assembly, not read); the GPU follows the C
  fallback in ovrlight.cpp (c + c * s / 256), assumed to be the same.

Not done:

1. Sonic and laser waves (wave.cpp Draw_Sonic, Draw_Laser): the sonic wave moves and tints pixels
   over a parallelogram with a per-pixel depth walk and radius/sine tables; it needs a second
   displacement kind reading a scene copy taken after the sprites (blit in VIEW_WORLD_SHOW, draw
   into the scene before the grade) and the radius/sine tables as a small texture. The laser wave
   (red channel gain) fits the gain blend with a per-pixel mask. Not started.
2. Cloak shimmer (cloak.cpp) and MODERN_HD optical camouflage
   (StealthEngineClass::Render_Optical_Camouflage, called from techno.cpp, outside this task's
   files): need the same post-sprite scene copy. Not started.
3. Weather depth (drops, dust puffs hidden behind buildings): the weather layer draws on the scene
   target, which has no depth attachment, and the world depth is created RT_WRITE_ONLY in
   gputerrain.cpp (not editable here). One-line change asked for: in
   gputerrain.cpp Ensure_Render_Targets, create `_RtWorldDepth` with `BGFX_TEXTURE_RT` instead of
   `BGFX_TEXTURE_RT_WRITE_ONLY`, plus an accessor `bool GpuTerrain_Get_World_Depth(uint16_t * idx)`
   returning `_RtWorldDepth.idx` under the same conditions as GpuTerrain_Get_World_Texture. Then
   fs_weather can sample it with the drop's z (ion.cpp computes it for the CPU test).
4. Spark pixels (ParticleClass::Draw_It Put_Pixel) and Draw_Depth_Shaded_Line still come through
   the CPU overlay without a depth test.

Cost (estimate): nothing when no such effect is on screen (empty lists, no copy, no map upload).
Otherwise one transient vertex batch per run of equal state per list (4 vertices of 48 bytes per
shape), a 2048x1280 R8 upload once per map, a sub-rectangle blit only on frames with an ion
blast. CombatFX's 600000-pixel budget is applied to the GPU shapes the same way.

Files: code/gpupost.cpp/.h, code/bgfxbackend.cpp (two calls), code/shaders/vs_worldfx.sc,
fs_worldfx.sc, fs_worldfx_map.sc (new; added to CMakeLists.txt and tools/build_shaders.ps1),
code/combatfx.cpp, code/partsys.cpp, code/hoverfx.cpp, code/blight.cpp, code/ionblast.cpp,
code/ovrlight.cpp.


### GPU world view: weather depth, waves, camouflage, depth-tested sparks and shaded lines (2026-11-14, built, never run)

Built to ERRORS:0 after each item (shaders rebuilt, 54 outputs). The game was not launched and no
screen was seen: everything below is by reading the code and the build. View off and compare
frames are meant to be unchanged: every new path is behind `GpuPost_Fx_Recording()` /
`GpuPost_Fx_Scene_Recording()` (= `GpuSprite_Skip_Cpu` and the programs exist), behind a world
depth that only exists while the view is active, or reduces to the old arithmetic (`k0 + 0`).

1. Weather depth (done).
   - gputerrain.cpp: `_RtWorldDepth` is created `BGFX_TEXTURE_RT` (point, clamp) when the depth
     format has `BGFX_CAPS_FORMAT_TEXTURE_2D`, else write-only as before. Direct3D 12 (bgfx
     renderer_d3d12.cpp, read): D32F is R32_TYPELESS with an R32_FLOAT view (D24S8: R24G8_TYPELESS /
     R24_UNORM_X8); the resource no longer has DENY_SHADER_RESOURCE, and bgfx moves it to
     DEPTH_READ when the world framebuffer is left and to GENERIC_READ when bound as a texture.
     The framebuffer itself is unchanged. New `GpuTerrain_Get_World_Depth(idx)` (same conditions as
     the colour texture) and `GpuTerrain_Ground_Depth(cell, vx, vy, &z)`: the terrain pass's depth
     at a pixel of a cell's tile diamond (same tile walk, draw point, base depth and Z byte).
   - ion.cpp: in the view (`_WeatherGpuDepth`) the CPU tests are off (its depth buffer holds no
     tiles or sprites) and the depth calibration samples `GpuTerrain_Ground_Depth` instead of the
     CPU buffer (same 48 bare-terrain samples, median bias). Drops, flakes, splashes (and their
     glints) and dust-storm puffs carry a depth code in the shape kind:
     kind + 16 * (z + 1), z = 0x8000 - ground row + bias - 6 (the CPU's key moved into the world
     pass's domain). Sand, motes, grit, leaves, glints and spores stay untested, as on the CPU.
   - fs_weather.sc / gpupost.cpp: per pixel, (z + 0.25) / 65535 < world depth or discard (the
     sprite pass's rule, a tie fails). The backend sets the depth texture and the world target's
     origin before `GpuPost_Submit_Weather` only on presents that show the world; otherwise a
     1 x 1 stand-in and the test is off. Streaks are no longer trimmed at five points in the view
     (whole streak, cut per pixel). Normal play: no code, test off, same output.
2. Sonic and laser waves (done). wave.cpp Draw_It on skip frames hands the same rows and spans
   (`Draw_Sonic_Gpu`, `Draw_Laser_Gpu`, once per wave per frame) to a new scene list with the
   row's CPU depth (Get_Scroll_Delta(zpix) - row - 2, converted). New shader fs_worldfx_scene.sc
   (vs_glow), drawn in VIEW_WORLD_SHOW right after the world target and before the grade (so
   graded like the world), from `_FxPostCopy`: a blit of the world target's affected area
   (+16 px) taken in that view, i.e. after the sprites and the world list. Depth is tested in the
   shader against the world depth. Sonic: Set_Sonic_Pixel per pixel, with RadiusTable (indexed as
   the flat array the CPU reads, so columns past 299 run into the next row) and abs(SineTable)
   uploaded once as a 300 x 302 R16 texture; the source pixel is the unmodified copy, as the
   CPU's walk order also always reads unmodified pixels. Laser: gain blend dst * (1 + LaserEC/256)
   on red, detail level 2 only.
3. Optical camouflage (done). cloak.cpp Render_Optical_Camouflage records the field after all of
   its existing tests (Modern HD, unrevealed enemy returns, bounds) when drawing into the
   composite on a recording frame; the shader repeats the CPU per-pixel code (mask, waves,
   std::round, snapshot clamp, chroma, sweep, rim, blend). techno.cpp calls it on skip frames too
   (both call sites, the cached-voxel one only when the GPU shows the image). The "cloak shimmer"
   is this field's rim shimmer (ShimmerPhase); the Classic ripple/predator draw is a GPU sprite
   already. Nothing is drawn for an unrevealed enemy, exactly as on the CPU.
4. Sparks and shaded lines (done). particle.cpp: spark pixels (colour and alpha-buffer darkening
   as before) go to the WORLD list as one-pixel quads with the CPU's zdepth (hardware test,
   graded like the CPU composite). dsurface.cpp Draw_Depth_Shaded_Line (LaserDraw detail 0,
   Tactical::Draw_3D_Line): one pixel quad per step (DDA, end pixel left out as the CPU loops do),
   each darkened by the alpha buffer as the CPU does, in the LIGHT list (after the weather,
   ungraded, as before in the view) and tested in fs_worldfx against the world depth (new: the
   LIGHT list's shader depth test, `u_fxLight`; off for the other lists).

Differences from the CPU look, by reading: scene-list effects read a copy taken after every sprite
and the world list (the CPU read the composite as drawn so far: a later-drawn object can now be
pulled into a sonic ripple or the camouflage, and two overlapping scene effects do not see each
other's result); the scene list is drawn after the WORLD list (smoke, sparks) instead of among
the objects; 8 bits per channel instead of 565; the shaded lines' pixels are a DDA, not the CPU's
3-axis Bresenham, and do not write depth; weather particles hidden per pixel instead of at five
sample points (closer to what the CPU intended). The camouflage's clamp uses the view, not a
smaller clip rectangle. The anti-aliased LaserDraw beams (detail > 0) are still GPU overlay lines
without a depth test (not part of this task's list).

Simulation random numbers (read): WaveClass uses Random_Pick only in Sonic_Damage (AI path,
unchanged); Draw_Sonic/Draw_Laser and the GPU versions use none. cloak.cpp uses none
(StealthEngineClass::AI advances ShimmerPhase per logic frame, unchanged; Evaluate_Camouflage and
Is_Unit_Revealed only read). ParticleClass::Draw_It and Draw_Depth_Shaded_Line use none.
LaserDrawClass::Draw_It (laser.cpp, Sim_Random_Pick) was not edited. Nothing GPU-side is read back.

Not changed: the four `if (!GpuSprite_Skip_Cpu)` wrappers in tactical.cpp (ground marks, ion
blast, puffs, Classic spotlights) stay; their effects are still recorded from CombatFX::Render once
per frame. Left as is to avoid touching tactical.cpp (works, no double recording).

Cost: nothing without such an effect (empty lists, no copy, no texture). Weather in the view: one
depth sample per particle pixel. Waves: one quad per row; camouflage: one quad per unit; one
sub-rectangle blit per present while any is on screen; the wave table (181 KB) once. Sparks and
shaded lines: one quad per pixel.

Files: code/gputerrain.cpp/.h, code/gpupost.cpp/.h, code/bgfxbackend.cpp, code/ion.cpp,
code/wave.cpp/.h, code/cloak.cpp, code/techno.cpp, code/particle.cpp, code/dsurface.cpp,
code/shaders/fs_weather.sc, fs_worldfx.sc, fs_worldfx_scene.sc (new), code/CMakeLists.txt,
modernization/tools/build_shaders.ps1.


### GPU world view: retained geometry, measured first and not started (2026-11-14, 15:00)

No code changed. The task was to remove the forced full tactical walk while the view is on by
retaining recorded geometry, but to measure first and stop if the gap to view off was already
under about 2 ms. It is.

Measured (same build: commit 536e9ec3 with the working tree as of 14:00, same map, Grassy Knoll
skirmish, a few minutes apart; BENCH values are per-call means, TSC/16, about 262,500 per ms;
tactical runs three times a frame: pan, background, foreground):

| field | view on (DEBUG_14-11-2026_14-40-02.LOG, lines 291-345) | view off (DEBUG_14-11-2026_14-36-12.LOG, last windows) |
|---|---|---|
| framems | 12.4-16.0 (most 13.4-15.0) | 17.2-19.2 |
| Average FPS (log end) | 65 | 51 |
| gscreen | 3.50-3.72M = 13.3-14.2 ms | 4.43-4.63M = 16.9-17.6 ms |
| tactical x3 | 0.74-0.87M per call = 8.5-9.9 ms a frame | 0.19-0.27M per call = 2.1-3.0 ms |
| shroud (inside tactical) | 1.01-1.13M = 3.9-4.3 ms (was 12.3 ms before slice 1) | 4-39k |
| tactical minus shroud (walk, record, Prepare, fills, foreground) | about 1.2-1.5M = 4.6-5.7 ms | |
| blit / submit / upload | 1.04-1.12M / 0.9-1.1M / about 400 | 2.7-3.0M / 2.0-2.6M / 0.65-0.69M |
| objects / glow / weather | 50k / 160k / 19k (0.2 / 0.6 / 0.07 ms) | 120-190k / 230k / 20k |
| gpu ms | 1.1-1.5 | 2.6-3.4 |
| crestore_kb / cupload_kb / cfull | 106-370 / 770-1130 / 0 | 990-5240 / (cut) / |
| [GPUSPRITE_STATS] | 1958-2018 records, all drawn; 555-571 KB hashed per frame; 39-337 atlas uploads per 256 frames; 0 LUT uploads after the first window | |

The 14-40-02 log prints GpuWorld=0/0 at startup but shows fullredraw=128, cfull=0 and true32
sprite stats from the first in-game window, so the view was switched on in game. Slice 1 of the
speed work is in this build (shroud fell from 12.3 to about 4 ms; crestore is the overlay's own
rectangles). Other view-off runs of the same build on smaller scenes: 7.3-9.4 ms (Reinforce
Phoenix Base, 14-33-35), 8.6-17.8 ms (14-24-35); 14-09-43 (Grassy Knoll, view off) 12.3-21.8 ms.
No view-on run exists for those scenes, so the comparison is valid for Grassy Knoll only.

Reading of the numbers: on Grassy Knoll the view-on frame is about 4 ms cheaper than view off,
because view off pays about 9 ms in blit/submit/upload of the full-resolution composite while the
view-on frame pays the walk. Of the 14 ms view-on frame, about 9 ms is the CPU walk (the full
shroud pass about 4 ms, the remaining cell/object walk, recording, GpuTerrain_Prepare and the
buffer fills about 5 ms) and about 4 ms is blit/submit. Retention would remove at most most of
the 9 ms; it is not needed to reach view-off parity on this map.

Not started, and why: retained terrain/light instances and retained tile-layer sprite records
need change signals at every writer of cell lighting, drawer, tint, overlay and shroud/fog state
and release hooks for shape sets, drawers (IsometricTileTypeClass::Free_Unused_Drawers,
LightConvert destruction) and theater changes; a missed writer shows a stale object. With the
view already faster than view off on the one comparable map, that risk was not taken. Nothing
"clearly safe" was worth a code change on its own: a forced-full-walk counter would read 100
percent today (fullredraw=128 already shows it).

Next, if wanted: (1) a view-on run on a smaller scene (Reinforce Phoenix Base) to see whether the
gap holds where view off is cheap; (2) if it does not, the cheapest target is the shroud pass
(about 4 ms: Draw_Shroud_And_Fog per cell only to refresh ShadowFrame/FogFrame), which could be
limited to cells whose shroud or fog changed before attempting full retention.

### Normal play (GPU world view off) slowdown: findings and fixes (2026-11-14, evening)

Nothing below was run in game. Measured = BENCH lines of the 13-14 Nov logs; read = code; estimate = not measured.

**Is it real (measured).** Yes. View-off skirmish frames went from about 1.6-3 ms (13 Nov 19:07-23:40; 14 Nov 00:03-01:27) to 6.7-8 ms (14 Nov 02:15-03:08) and 8-18 ms (14 Nov 12:29-14:36; Grassy Knoll 14.8-18.2 ms, Average FPS 51-68). AI, findpath, threat, shroud and the weather bench stay at 0.00-0.08 ms per frame and there are no relights: the slowdown is render cost. GameSpeed 0 (unpaced) and RenderFPS 0: the loop is not capped, so this is lost game speed too.

**Why the cliff (read).** Video_Present_Playfield_If_Dirty presents at most once per display interval. While frames took 2 ms only about one frame in eight paid for a present; once a frame is longer than the interval every frame does, so blit = upload + submit per frame (14:36: blit 11.0 ms = upload 2.7 + submit 9.3).

**Cause 1: one bgfx texture update per dirty rectangle (measured and read).** bgfx's D3D12 TextureD3D12::update creates a new committed upload buffer and transitions the whole frame texture twice for every updateTexture2D. Across about 5800 view-off BENCH lines: 1 rect (full upload, 15 MB) submit 3.3 ms / gpu 0.44 ms; 11-25 rects (1.5 MB) 5.6 / 1.6; 26-40 rects 8.3 / 2.6; over 40 rects 16.3 / 4.0. About 0.2 ms submit and 0.07 ms GPU per update, bytes almost free. The stage 2 dirty-rect upload (from about 22:40 on 13 Nov) therefore costs more per present than the full upload it replaced, hidden until frames got slower than the present interval.
Fix: compositedirty.cpp Merge_Upload_Rects joins rectangles cheapest first while the box adds at most 512K unsent pixels; above 6 left, one full-width band of the rows they span (contiguous: referenced, not copied). Same for the sidebar. Interface mask: Backend_Set_Ui_Mask joins tile rows into one update up to 1M pixels. Estimate: Grassy Knoll 35 rects to 1-6 updates, submit 9.3 -> about 3.5-4.5 ms, gpu 3.1 -> about 0.8-1.3 ms.

**Cause 2: the tactical input gadget named as interface (read; timing measured).** gscreen.cpp names every gadget's rectangle for the interface mask, including DisplayClass::TacButton, which spans the whole tactical view and draws nothing. That filled all 2048 interface slots every frame: 4 MB of copies plus about 2M pixel compares at open/close, and another 2M compares in Ui_Send_Mask (inside the upload bench). The upload bench rose from 0.04 to 1.5 ms between the 01:27 and 02:11 logs (the interface mask landing) and to 2.3-2.7 ms later; gscreen time outside tactical and blit rose from about 0.6 to 2.4-5.3 ms. Fix: gscreen.cpp skips a gadget that covers the whole tactical view (nothing it drew is lost; a spill outside a named rectangle stays graded, the documented failure direction). Estimate: upload bench 2.7 -> about 0.1-0.3 ms, gscreen 2-3 ms less.

**Not found as causes (measured/read).** Weather layer: GpuPost_Submit_Grade, _Weather and the flash submit nothing without weather (Weather_Live, grade within 0.2% of 1); weather bench 0.02-0.08 ms. Restore pass: one batched draw, only for masked tiles. Shroud mask: one bbox update. cfull: 0-14 per 128 frames, causes tactical_full only (scrolling); no raw-lock or coverage fallbacks.

**Not fixed, open.** About 2-3 ms per frame of gscreen time outside tactical and blit is not accounted for by the logs (sidebar, HUD, battle overlay, object interface scopes: needs a bench). bgfx's per-update committed buffer is the root cost; a ring upload buffer in renderer_d3d12.cpp, or one staging texture plus bgfx::blit per rectangle, would make small updates cheap (larger change, third-party code). The 14:40 Grassy Knoll log (startup GpuWorld=0/0 but fullredraw every frame, shroud 4 ms, upload 0) looks like the world view switched on in game (assumed). Files: code/compositedirty.cpp, code/bgfxbackend.cpp, code/gscreen.cpp. Build ERRORS:0.


### True-colour voxels in the GPU world view (2026-11-14, built, never run)

On true-colour frames of the view, voxel images (cached bodies, uncached turrets/aircraft/bullets/voxel anims through Blit_Block, and the unit turret compositor) are drawn from a true-colour twin: the voxel's own colour index plus a continuous shade (the lighting row before rounding, scaled by per-row brightness fitted from VOXELS.VPL), coverage checked against the CPU's 8-bit pixels. The twin rides on the existing 8-bit voxel record (p2.w = 2, sampler 8, RGBA8 4096^2 voxel page in four LRU quadrants, 64 MB GPU); CPU side a 16 MiB LRU cache of compressed twins (voxtc.h, stbuffer.h VoxelTcCache). Compare and parity frames keep the 8-bit path; view off adds only flag tests. Build ERRORS:0, shaders 54 outputs, ctest 19/19. Details, memory budget and what remains: docs/true_32bit_colour.md section 2.1.


### GPU world view: light pass (2026-11-14, built, never run)

The lighting work (structure lights with power response, structure lamps, light tower pools, head- and taillights, transient flashes, Tiberium) now reaches the GPU world view as world lights: applied per pixel at each pixel's world position rebuilt from the world depth (height aware: pools bend over ramps and stop at cliffs, headlight pools are cut to their lamp's beam and stop at structures), units/infantry/aircraft lit per object (they write no depth; alpha mark in the world target), TC32 emissive held bright, structure lamps as emissive flares. WORLD list before the grade, FLASH list where the transient glows were. Tiled (64 px) binning, nothing when no light is in view. Normal play and compare frames unchanged (old glows). New code/gpulight.cpp/.h and shaders/fs_worldlight.sc; edits in tactical.cpp, gpusprite.cpp/.h, fs_gpusprite.sc, gputerrain.cpp (world alpha), bgfxbackend.cpp, CMakeLists.txt, build_shaders.ps1. Build ERRORS:0, shaders 57 outputs. Details, values and what remains: docs/gpu_lighting.md.


### GPU world view: shadows from lights, simulated HDR, bloom, lights under a dimmed backdrop (2026-11-14, evening; built, never run)

Request: "Shadows, simulated HDR and whatever else." GPU world view only (true colour, Modern HD); view off and compare frames reach none of it (empty light lists, no world pieces). Build ERRORS:0, shaders 63 outputs with --Werror, ctest 18/19 (netpacket: another session's network edits). Nothing was launched or seen.

1. Shadows (done). The light shader marches each pixel's line to its light's source against a per-cell occluder height map (512 x 512 R16, bilinear: ground height, 0 under shroud; visible, uncloaked, unfogged structures raised to ground + 200 x art Height=), soft by a smoothstep band that widens with distance. Structure lights (source raised on the building, own foundation ignored), head- and taillights, headlight pools (from the lamp) and the FLASH list cast; tower discs, Tiberium and flares do not; units do not occlude. Map kept in tactical.cpp (rolling 8 rows a frame, structures every light frame, changed cells uploaded as one rectangle).
2. Simulated HDR (done for the FLASH list). Flash energy E = sum of -ln(1 - a) into a world-size RGBA16F target (new view 8), shown by a resolve where the FLASH list was drawn: S + (b - S)(1 - exp(-E')). Unlit pixels are discarded (bit-exact); in-range flashes equal the old screen blend algebraically; only E past 2.6 (above any single flash) spills to white and blooms. WORLD lights, Tiberium haze and the lightning flash stay 8-bit (graded / approved).
3. Bloom (done). Over-range energy only, 1/2 to 1/16 down and back up (views 9 to 15), gain 0.45 over four levels, resolve covers the flash tiles plus 128 px, before the shroud and the interface.
4. Lights under a dimming menu backdrop (done): WORLD list with blend factor b (dst + lit (b - dst)), FLASH resolve with b in the curve. Facade shading by direction: left out (single-row depth gives no normals).

View numbering changed: VIEW_HDR_ENERGY 8, VIEW_HDR_BLOOM0..+6 9-15, VIEW_POST_OVERLAYS 16, VIEW_ZOOM 17, VIEW_PRESCALE 18, VIEW_PRESENT 19. Cost estimates, values and details: docs/gpu_lighting.md sections 9 to 15. Files: code/gpulight.cpp/.h, code/shaders/fs_worldlight.sc, fs_hdrbloom.sc (new), fs_hdrresolve.sc (new), code/tactical.cpp, code/bgfxbackend.cpp, code/CMakeLists.txt, modernization/tools/build_shaders.ps1.


### GPU world view: sprite record lifetime crash, vanishing units and interface, washed-out lit structures, rotor alpha (2026-11-15; built, never run)

Reports: crash 14 Nov 22:36:51 (exception-20261114-223651-19644, access violation in Hash_Bytes from Ensure_Slot / Emit_Record / GpuSprite_Submit, present run from the message pump inside GScreenClass::Input); "vehicles and GUI elements sometimes disappear when I scroll"; a structure washed almost white with a hard cream ellipse under it at night; "aircraft blades and jet/fan effects have no alpha and look oversized". Nothing was launched or seen. Build ERRORS:0, shaders 63 outputs with --Werror, ctest 18/19 (netpacket only).

1. Crash (cause read from code, matches the dump). Sprite records hold pointers (drawer, remap, shape set, TC32 frame) and were only resolved at submit. Video_Present_If_Dirty skips a present inside the display interval and leaves the frame marked; the next present then came from the message pump of the next loop (Keyboard Check in GScreenClass::Input), after Logic.AI had run, with the old record list. In between, converters are freed: ColorScheme::Build_Light_Converters / Drop_Object_Tint_Cache on a relight, the object tint cache (8 per scheme) evicting and deleting a converter (that one can even happen inside one frame when a lit base needs more than 8 tints), IsometricTileTypeClass::Free_Unused_Drawers. Ensure_Slot then read Plain_Translator from a freed converter (0x38323258 is text; ebx 0x200 = the 512-byte translator hashed at line 1095). Fix: the frame is baked when its recording ends (GpuTerrain_End_Recording, called in GScreenClass::Render before Blit_Display): every record resolved to slots, atlas places, vertices and parameters, records dropped; the submit, whenever it comes, draws only the baked buffers (gpusprite.cpp Bake_Records / GpuSprite_Submit). Converters deleted while records are pending wait in a deferred-delete list (GpuSprite_Defer_Delete; scheme.cpp Release_Light_Converter, isotype.cpp Free_Unused_Drawers) and are deleted right after the bake. With no record pending (view off, any frame outside a recording) the delete happens at once as before; no pixel depends on when memory is handed back. Cost: none added (the same emit, run earlier); a few converters live one frame longer.
2. Vanishing units and interface (cause read from code, not proved by a log). (a) Colour table slots: one per (drawer, remap) pair per frame, 128 of them; tile drawers are one per exact cell tint, so a lit night view at 4K can need more. A record with no slot is not drawn although its CPU draw was already skipped, and the records emitted last (foreground units, then the interface layer) are the ones that lose. LUT_SLOTS is now 252 (16380 rows, the D3D12 limit). The 21:56 log shows windows with up to 9 records a frame recorded and not drawn, which fits but does not prove it (the reason was only logged on compare frames). (b) A present from a message pump inside the render would have shown the world with only the sprites recorded so far: Video_Present_Playfield now waits while a world frame is being recorded (GpuSprite_Is_Recording; only ever true with the view on). New log line every 256 frames: [GPUSPRITE_LOSS] no_table / no_atlas / overflow (records skipped by the CPU and not drawn by the GPU), slots_peak, deferred_presents (presents of a frame baked by an earlier render), mid_frame_presents, deferred_deletes. If vanishing persists with no_table=0 and mid_frame_presents=0, the cause is elsewhere.
3. Washed-out structure with a cream ellipse (cause read from code, best match to the picture). The light tower's DISC pool lit every pixel whose ground position fell inside the disc whatever its height, so the tower (or a structure the beam rests on) took the whole pool over its body; and a light-source structure's own POINT light (centre on its foundation, height counting double) lit its own body near full strength. The CPU draws both under the sprites. Now: DISC lights only the ground (fade 16..56 leptons above the pool, shader and per-object weight), evenly lit to 45% of the radius instead of 82% (GPU only; the CPU disc is unchanged); a structure's own light keeps at most a fifth on its body above 20..60 leptons inside its footprint radius (GpuWorldLight::OwnRadius, t2.w of POINT). The "ghost silhouette" in the picture is not explained separately; expected to be the same over-lighting seen through the depth reconstruction.
4. Rotor alpha (cause read from code). Draw_Main_Rotor (Harpy rotor and its ground shadow) and Draw_Rotor_Blur_Disc (Orca fans, transport and carryall rotors) blend per pixel into the composite; in the view the composite there holds only the overlay key, so each touched pixel became an opaque mix of rotor and key colour and the faint full disc showed as a solid ellipse. Now on those frames the same per-pixel opacities go to the GPU WORLD effect list as runs of equal colour and opacity (new GpuPost_Fx_Span; opacity steps of 4/256), disc under blades per pixel as on the CPU. Checked the same class: RROTOR shapes (sprite sink, translucent and predator handled), hover ground effect, combat effects, particles, ion blast, building light lines, laser/wave, cloak, depth-shaded lines (all already have GPU paths), stealthfx shimmer (already off in the view), voxel shadows (sprite darken records). Cost estimate: a Harpy rotor about 1000-1500 spans, a twin-rotor transport about 300; 200 bytes each.

Not done this round: the stealth shader, the water shader and the frame-time logging fields (items 3-5 of the request). Files: code/gpusprite.cpp/.h, code/gputerrain.cpp/.h, code/gscreen.cpp, code/video.cpp, code/scheme.cpp, code/isotype.cpp, code/tactical.cpp, code/gpulight.cpp/.h, code/shaders/fs_worldlight.sc, code/gpupost.cpp/.h, code/aircraft.cpp.


### GPU world view: stealth shader, water shader, frame time split logging (2026-11-15, later; built, never run)

Requests: "Water shaders and stealthed shaders pls"; frame-time question 1 fields. GPU-drawn Modern HD frames only; view off, compare frames and Classic unchanged. Nothing launched or seen. Build ERRORS:0, shaders 63 outputs with --Werror, ctest 18/19 (netpacket only). Model, every value and limits: docs/gpu_water_stealth.md.

1. Stealth. cloak.cpp, after all its visibility tests, tags the object's own sprite record (GpuSprite_Tag_Cloak); the bake turns tagged records into silhouette quads (atlas place, image size, phase, strength, edge, sweep) for the scene pass, where fs_worldfx_scene.sc kind 3 bends the picture behind the object's silhouette (ripple plus edge bend, one-pixel fringe, faint edge highlight, (de)cloak sweep band). Shape-drawn cloaked objects (infantry) now get it too (techno.cpp Gpu_Cloak_Tag_Shape). Hidden enemies are never drawn, so never tagged; nothing reaches lights, shadows, occluders or bloom; the interface layer is drawn after. Fallback: the old elliptical field when no record can be tagged. Values: gpupost.h GpuCloakLook.
2. Water. Terrain instances of LAND_WATER cells carry 1 + their land sides; fs_gputerrain.sc ripples the tile art by up to a pixel inside the diamond, adds sky glints scaled by the water's own lit brightness, fades toward land sides with a faint shore line, and marks water in the world alpha (2/255, only while on). fs_worldlight.sc makes each light glint on marked pixels at ground height (occluder map), so bridges, structures and units over water do not. Ice and beach are not water. Clock: game frames plus render interpolation (still when paused), captured at record time. Values: gputerrain.h GpuWaterLook.
3. Frame time split (logging only). New line every 128 frames: BENCH frame_split frames, tac_frame (all three tactical passes per frame), gs_pre, gs_drawit, ui_draw, ui_close, blit_pre (ms per frame), presents, frame_call (ms per bgfx::frame()) and frame_calls, and the existing sidebar/power/tabs benches. steady_clock only; no behaviour change. BENCH_RADAR is still not started (would need radar.cpp). The bgfx upload-buffer patch was not done.

Files: code/gpusprite.cpp/.h, code/gpupost.cpp/.h, code/shaders/fs_worldfx_scene.sc, code/cloak.cpp, code/techno.cpp, code/gputerrain.cpp/.h, code/shaders/fs_gputerrain.sc, code/gpulight.cpp/.h, code/shaders/fs_worldlight.sc, code/tactical.cpp, code/gscreen.cpp, code/bgfxbackend.cpp/.h; new docs/gpu_water_stealth.md.


### GPU world view: tower pool shadows, unit shadows from lights, vehicle facing, building side and height (2026-11-15, late; built, never run)

Approved by the user: three items left out of the last lighting round, plus a fourth (buildings) added during the round. GPU world view only; view off, compare and parity frames reach none of it. Nothing launched or seen. Build ERRORS:0, shaders 63 outputs with --Werror, ctest 18/19 (netpacket only). Details, every value, costs and what remains: docs/gpu_lighting.md section 16.

1. Light tower pools cast shadows (done). DISC records carry the lamp (tower centre + 430 leptons, the beam-line origin in blight.cpp) and a clear radius; the existing Shadow() traces lamp to pool pixel. Open ground unchanged.
2. Units cast shadows from lights (done). Up to two strongest traced WORLD lights per vehicle, aircraft or infantryman, picked at record time at the drawn (smoothed) position; vehicles and aircraft project their own 8-bit atlas outline (records tagged while drawn, atlas place added at the bake), infantry a soft ellipse; only that light's weight is reduced. Cloaked units cast nothing; shadows are cut before fogged/shrouded cells (sampled per cell). Casters binned into WORLD tiles, walked alongside the light loop.
3. Direction-aware light on vehicles (done). Per-voxel normals rotated per section into the view's screen frame, one octahedral byte each in the plane's top byte, carried through the image, compositor and CPU cache (16 -> 24 MiB budget) into the voxel page's alpha (no GPU memory added); the per-object gain is shaped by wrap lighting toward the lights' main direction. Base shading untouched; zero gain = identical pixels.
4. Side and height shading on buildings, no face map (done). Footprints captured with the occluder map; per pixel the nearest-front building whose ranges hold it; side bias from the screen column across the footprint, height bias from the screen row, both continuous over every sprite of the building, fading in above the base and out at the box; walls left out; DISC, flares and objects-only lights left out. No face-map hook added.

Files: code/gpulight.cpp/.h, code/shaders/fs_worldlight.sc, code/tactical.cpp, code/gpusprite.cpp/.h, code/shaders/fs_gpusprite.sc, code/voxtc.h, code/voxlib.cpp, code/voxdrsys.cpp/.h, code/stbuffer.cpp/.h, code/techno.cpp, docs/gpu_lighting.md.


### GPU world view: structure lamps on empty ground (2026-11-15; built, never run)

Report: "Building blinking lights still render off structure, seems like a map offset" (GPU view, night, a Nod base; lamp flares on open ground, other buildings' lamps right). Nothing launched or seen. Build ERRORS:0, no shaders touched, ctest 18/19 (netpacket only). Details: docs/gpu_lighting.md section 17 (and the corrected placement note in 3.5 and the hidden-sources note in 2).

1. Placement traced end to end and found right: lamp offsets from the drawn frame's canvas centre, added to the same `Coord_To_Pixel(Render_Coord())` point the CPU draws the building (or the overlay anim, plus its YDrawOffset) at, in view pixels on both sides of the shader. No map, scroll or elevation offset is missing or doubled; water glints cannot produce these (water-marked pixels only, flares never glint).
2. Cause (read from code, best match to the picture): the gather emitted lamps and light pools for structures the draw leaves out, VISUAL_HIDDEN (an enemy structure in a stealth generator's field) or not down. Their lamps landed on the empty ground where the unseen buildings stand, and also gave the cloak away. GPU view now skips them by the draw's own test (tactical.cpp structure loop; light towers likewise). The view-off CPU path keeps the same leak (unchanged by rule; needs the user's go-ahead).
3. Second cause fixed (read from code, not tied to the picture): structlights.cpp cached lamps and masks by shape address forever, while shape memory is freed and reused in play (theater mixfile recache, Free_Image, Free_Buildup_Data). Entries now carry a frame fingerprint and are rescanned on mismatch; identical results whenever the cache was right.
4. Log: `[GPULIGHT_LAMPS]` every 256th GPU light frame (flares, hidden_structures, up to six lamps with type, cell, art offset, offset from the building pixel, view pixel).

Files: code/tactical.cpp, code/structlights.cpp, docs/gpu_lighting.md.


### GPU world view: wet pavement, temporary weathering, fair-weather clouds (2026-11-15; built, never run)

Wishlist: "pavement/roads glistening in the rain", "temporary weathering of mechanical units and structures during weather events", "cloud layer shader". Started by a session at about 03:20 to 03:39 that ran out of usage mid-edit (it left the surface state, the fair-weather clouds and stealth on buildings, undocumented, with one compile error); finished by a scheduled run after it. GPU-drawn Modern HD frames only; view off, compare and parity frames and Classic unchanged. Nothing launched or seen. Build ERRORS:0, shaders 63 outputs with --Werror, ctest 18 of 21 (netpacket fails as before; gamedirs and wdtcontract not run, their executables are not built). Model, every value, costs and limits: docs/gpu_weather_surfaces.md.

1. Surface state (interrupted session; ion.cpp `IonStormClass::Render_Surface_State`): wet, falling rain, snow dusting, dust film, each 0..1, building over 12 to 25 s and fading over 60 to 120 s of game time, never saved, rebuilt from the weather schedule after a load. Compile error fixed (`_SurfFrame` used before its definition). Read once per game frame by tactical.cpp `Gpu_Surface_Weather`.
2. Wet pavement (done). Tiles whose own land type is road and that are not dirt road pieces, plus the pavement sets, carry code 32 in the terrain instance while wet; fs_gputerrain.sc makes them a little darker and more saturated, adds a sky sheen in slow puddle patches fixed to the map and a shimmer scaled by falling rain, all times the pavement's own lit brightness, and marks them in the world alpha (5/255). fs_worldlight.sc reflects each light on marked pixels at ground height (even sheen plus broad glints, stronger in rain). Other ground keeps the V9 grade only. Fades as it dries.
3. Temporary weathering (done). tactical.cpp tags the sprite records of uncloaked, normally seen vehicles, aircraft and structures (not infantry, animations or the interface); a ninth parameter texel per sprite carries it; fs_gpusprite.sc adds a wet sheen, a snow dusting and a dust film, each following its state. Vehicles use their voxel normals; structures and shape-drawn vehicles have no per-pixel information in the sprite path, so a screen-row guess is used at a weaker cover. House colour keeps most of itself. Records tagged for the stealth shader or in a building's cloak group take nothing.
4. Fair-weather clouds (interrupted session; read end to end, coherent): scattered patch shadows up to 11% in clear weather from the cloud noise thresholded to a coverage, handing over to the overcast layer as cover rises. One fix: they were also drawn with the view off (the overlay is a present-time layer); tactical.cpp now passes strength 0 unless the world view is active.
5. Also found from that session, not reviewed in depth: stealth on buildings (cloak.cpp/.h, gpusprite, gpupost, fs_worldfx_scene.sc kind 4, building.cpp, anim.cpp, techno.cpp; cites a section 2.1 of gpu_water_stealth.md that was never written); blight.cpp hides a hidden enemy tower's pool and beam on both paths, which changes the view-off picture and was earlier left for the user's go-ahead.

Values: gputerrain.h `GpuSurfaceLook`. Cost estimates at 4K: nothing in dry weather beyond 12.5% more sprite parameter data; wet pavement under 0.05 ms with a few roads, 0.15 to 0.3 ms for a fully paved view; weathering 0.05 to 0.15 ms for a large base. Files: code/gputerrain.cpp/.h, code/shaders/fs_gputerrain.sc, code/gpulight.cpp/.h, code/shaders/fs_worldlight.sc, code/gpusprite.cpp/.h, code/shaders/fs_gpusprite.sc, code/tactical.cpp; new docs/gpu_weather_surfaces.md.


### GPU world view: stealth on buildings reviewed, detection rules, show hidden objects (2026-11-15, afternoon; built, never run)

Direction from the user: "We're focusing exclusively on the GPU build now for anything graphical." Three items, in order. GPU world view frames only (view off, compare and parity frames reach none of the new drawing). Nothing launched or seen. Build ERRORS:0, shaders 72 outputs with --Werror, ctest 18/19 (netpacket only, as before).

1. Stealth on buildings (interrupted session's work) reviewed end to end and finished: one silhouette per structure across body, extras, turret and its animations (kind 4); a structure hidden from the player (`Visual_Character` HIDDEN) opens no group and has no draw, light, lamp, animation, weathering or shadow. Added: a fading or cloaked structure the player still sees gives less light as it fades, none at a full cloak (tactical.cpp structure light loop). Written: gpu_water_stealth.md section 2.1.
2. Detection rules traced (gpu_water_stealth.md section 2.2): the drawn form of `Visual_Character` decides drawing (sensors do not enter it, so a sensed CLOAKED enemy is not drawn by the CPU path either); sensor arrays (`CellClass::Is_Sensed`) give targeting, the radar blip and EVA, and the box and health bar of a sensed underground unit; scanners next to a cloaked unit or structure make it shimmer or uncloak. Fixed: `StealthEngineClass::Is_Unit_Revealed` had invented reveal radii (3-cell scanner, 1-cell bump), now the sensed cell flag only (shared with the view-off path; only the look of drawn objects changes); the GPU view no longer records the body of a unit travelling underground (`LAYER_UNDERGROUND`), which could take per-object light where a pixel passed the depth test. Left for the user: whether sensors should make a cloaked enemy drawn on the battlefield (a change to the non-raw `Visual_Character`, which also drives hover and selection).
3. Show hidden objects (new docs/gpu_hidden_objects.md): Options > Video > Display "Show hidden objects", `[Video] ShowHiddenObjects`, default on, local display setting. Units and infantry seen normally and near possible cover are drawn a second time in the interface layer (under every interface record) as a thin house-colour outline with a faint fill, only on the pixels the world depth hid (sprite program overlay mode, `s_worldDepth` read in the interface view); fades over 6 game frames. Underground units: a dashed, pulsing ground ellipse with soft ripple rings, for the player's own and allied units always and for another house's only under the exact `Draw_Post_Render` sensed-underground test. Never over shroud or fog; nothing for cloaked units. The options screen is not reachable during a match.

Cost estimates: building stealth under 0.05 ms per large structure; hidden outlines well under 0.1 ms for 50 units near cover; nothing when no such object is in view. Files: code/cloak.cpp/.h, code/tactical.cpp, code/gpusprite.cpp/.h, code/shaders/fs_gpusprite.sc, code/options.cpp/.h, code/shellsetup.cpp; docs/gpu_water_stealth.md (2.1, 2.2), new docs/gpu_hidden_objects.md.


### Soft shroud and fog edge smoothing (2026-11-15; built, never run)

Request: "Shaders to smooth fog of war and shrouding edges. Reveal should be pretty quick still." Nothing launched or seen. Build ERRORS:0, shaders 69 outputs with --Werror, ctest 18 of 19 (netpacket fails as before). Details, every value and limits: docs/shroud_edge_smoothing.md.

1. Cause (read from code): the mask baked a steep per-texel darkness from the distance to hidden cell squares (a staircase of cell diamonds, rounded by half a cell), 4 texels per cell, plain bilinear in the diamond-projected space, 8 bit; the border fade was baked in too. Model of a flat-on-screen staircase: the edge contour wandered 0.575 cell.
2. Now: the mask holds blurred coverage (biweight kernel, radius 1 cell at the default half-cell feather, same 3x3 rebuild and same uploads) in the texel channels; new fs_shroud.sc reconstructs it as a cubic B-spline, maps it to darkness per pixel with a smoothstep (edge centred as before, ramp one feather width into the lit side), computes the border fade per pixel, dithers where transmission changes, and drifts the edge by at most 0.04 cell (frozen on pause). Contour wander 0.088 cell. Hidden cell centres stay fully black; hidden cell corners lighten at worst to 0.42 darkness and at most 0.25 cell deep; a lone lit cell darkens at its centre (0.76).
3. Reveal: clearing 5 to 3 ticks (0.33 to 0.20 s at 15 ticks/s); fog returning 5 to 6 ticks (0.40 s). The blur is spatial only.
4. All three shroud draw sites use the new program (GPU world view, view-off scene path, present path); the shroud is drawn before every interface layer on the GPU view, so nothing is multiplied there; on the view-off path messages and tooltips are restored by their interface scopes.
5. Estimated cost at 4K: +0.1 to 0.3 ms GPU (four taps instead of one, early discard); no extra uploads at the default feather.

Files: code/shroudfx.cpp, code/shaders/fs_shroud.sc, vs_shroud.sc, varying_shroud.def.sc, code/gpupost.cpp/.h, code/bgfxbackend.cpp/.h, code/video.cpp/.h, code/CMakeLists.txt, tools/build_shaders.ps1, tools/shroud_edge_model.py, docs/shroud_edge_smoothing.md.


### GPU world view: layered water, waterfalls, crater puddles, mist (2026-11-15, later; built, never run)

Brief: rework the water as layers over the original art (user: "feels like a distortion effect on the existing texture... layer in"), then waterfall intensity, rain pooling in craters, and mist near water. GPU world view in Modern HD only; the view-off path is frozen and not touched. Nothing launched, deployed or seen. Build ERRORS:0, shaders 72 outputs with --Werror, ctest 18 of 19 (netpacket fails as before). Model, every value, costs and limits: docs/gpu_water_stealth.md section 3 (rewritten), docs/gpu_weather_surfaces.md section 9.

1. Layered water (done). New per-cell water field (512 x 512 RGBA8: shore distance by chamfer distance through same-height water, waterfall churn, mist proximity, crater marks), rebuilt on a map/water change (rolling 32-row check per frame), read per pixel with the cell carried in the terrain instance code. fs_gputerrain.sc layers over the lit art: depth tint (temperate / snow), caustics in the shallows by day, two drifting wave layers aligned with the director's wind shading the water and catching the sky, sun sparkles on the steepest facets, two lapping foam lines along the shore distance, rain rings and roughness. The art still moves at most a pixel. Shared shader code: shaders/water_common.sh.
2. Reflections (done, except clouds). fs_worldlight.sc reflects each light on the same wave normal (specular toward the light), so reflections break up and shimmer. Cloud shadows carried by the waves: not done (the cloud layer is a present-time overlay in bgfxbackend.cpp).
3. Waterfalls (partly done). Identified from data: the theatre's WaterfallEast/West/North/South tile sets (their falling water is an attached tile animation, WA01X..WD04X). Done: churn foam spreading into the water at each fall's foot and a soft mist plume there, both stronger with wetness. Not done: falling streaks on the fall itself (needs the animation's sprite records tagged in gpusprite.cpp, under edit by another session; drawing over its rectangle would streak the rock too).
4. Crater puddles (done). Crater smudges pool, scorch marks only darken; the puddle shape comes from the crater field with a noise rim and shrinks as the ground dries (Render_Surface_State wet). Darker centre, sky sheen, drop rings in rain; lights reflect in them in the light pass. Ground pixels only (object mark, occluder map), under shroud nothing.
5. Mist (done). Low banks over and near water (field proximity), drifting downwind; a slow spell curve of the game clock raised at night and after rain, none in ion storms, blizzards or dust; the level eases in and out over about 30 s of game time, never pops; opacity hard-capped at 0.28.

New program fs_waterfx.sc (vs_glow), drawn by GpuTerrain_Submit_Water_Fx in VIEW_WORLD_SHOW around the light pass (puddles before, mist and plumes after), scissored to the world pieces; no new view. Estimated cost at 4K: 0.5 to 0.8 ms GPU in the worst case (half the view water, rain, mist, craters, lights), nothing for an item whose subject is not in view.

Files: code/gputerrain.cpp/.h, code/shaders/fs_gputerrain.sc, vs_gputerrain.sc, varying_gputerrain.def.sc, water_common.sh (new), fs_waterfx.sc (new), code/shaders/fs_worldlight.sc, code/gpulight.cpp/.h, code/tactical.cpp, code/bgfxbackend.cpp (two calls), code/CMakeLists.txt and modernization/tools/build_shaders.ps1 (fs_waterfx job), generated shader headers, docs/gpu_water_stealth.md, docs/gpu_weather_surfaces.md.


### GPU world view: range rings for selected artillery (2026-11-15; built, never run)

Wishlist: "project minimum attack range for artillery vehicles ... deployment and attack ranges ... as individual units or a group, not dissimilar from KOTH but less intense". New code/rangering.cpp/.h (picked up by the source glob), one include and one call in code/tactical.cpp beside BuildGrid_Draw. GPU world view only; nothing drawn with the view off. Nothing launched or seen. Build ERRORS:0, ctest 18 of 19 (netpacket fails as before; gamedirs and wdtcontract excluded). Model, sources, every value, costs and limits: docs/range_rings.md.

1. Who: decided from rules data, not names. A vehicle with DeployToFire (previewed, dashed, as the envelope of the structure it deploys into), that structure once deployed (UndeploysInto is a DeployToFire vehicle), and any other vehicle with a weapon MinimumRange. Current rules: Artillery ART2 and Deployed Artillery GAARTY, Juggernaut JUGG and Deployed Juggernaut DJUGG, Hover MLRS HVR, Reaper REAPER. Own selected units only.
2. Numbers are the simulation's: TechnoTypeClass::In_Range solved for distance per direction with the ground height there (three dimensional minimum range; for lobbed weapons the trajectory test, not Range). Finding: Artillery and Juggernaut can fire out to about 21.6 cells on level ground, not the INI's 18, because Init_Max_Speed derives the shell speed from Range x gravity x 1.2 and In_Range only asks whether the shot can arrive. The ring shows 21.6; Weapon_Range (18) still governs target scanning.
3. Drawing: 128 ground samples a ring, bent over ramps and cliffs, broken at the shroud and map edge; thin anti-aliased overlay lines, band tint and dead-zone hatch as even-odd scanline rectangles; house colour at low alpha, 0.15 s fade, no pulse. Groups: one outline of the union of the units' firing areas (and only the combined dead zone inside), no per-unit rings or tint; cap 32 units.
4. Cost (estimates): nothing selected is a scan of the selection; one unit about 0.05 to 0.15 ms, a 30-unit group about 0.1 to 0.3 ms standing and 1.5 to 4 ms while the whole group moves.

Files: code/rangering.cpp/.h, code/tactical.cpp, docs/range_rings.md, tools/_rr_scan.ps1 (rules scan).


### GPU world view: ground shading, relief, grass, Firestorm Tiberium ground, tint and bleeding (2026-11-15, evening; built, never run)

Brief: relief mapping on cracked terrain, grass life, shading on the Firestorm Tiberium goop, large-scale tint variation and bleeding near water and Tiberium, all procedural on the existing tile art (no new art). GPU world view, Modern HD, true-colour frames only; the view-off path is untouched. Nothing launched, deployed or seen. Model, every value, how ground types are identified, costs and limits: docs/gpu_ground_shading.md. Look values: GpuGroundLook in code/gputerrain.h.

1. Relief (a) done: the tile art's luminance read as height (four neighbouring atlas taps at the art's resolution, same light-band row), a gentle shade from a fixed up-left light, strongest on rough and cracked ground, mild on clear, off on water, pavement, roads and anything unclassified; taps never leave the tile's diamond and the effect fades over its last art pixel (no seams). (b) in the light pass NOT done: the light pass has no per-pixel normal and the world target's alpha is spoken for; it needs a second colour attachment on the terrain pass (RG8 relief normal) that the sprite pass also writes flat, i.e. a change in gpusprite.* (another agent's files). Described in the doc.
2. Grass done: ground classes from the theatre INI tile sets (clear, green; blend tiles use the art's greenness as a mask), slow wind bands travelling with the director's wind with gusts and fine shimmer in the crests, stronger in storms and rain and dust, still when paused. Not on the snow theatre, Tiberium, or sprites.
3. Firestorm Tiberium ground done: the data shows Firestorm adding tile sets 74 to 81 (Crystal, Clear/Crystal LAT, Swampy, Swampy LAT, Blue Mold, Blue Mold LAT, Crystal Cliff, Kodiak Crash) and the Fona terrain objects (sprites). Most likely the Blue Mold ground (plus crystal and swamp) is what was meant; they get a wet look, a slow sheen and an uneven, very slow glow stronger at night and gated by the pixel's own light (no glow under shroud). Tiberium crystals (overlay sprites) left alone.
4. Tint and bleeding done: slow world-space brightness (+/-6% peak) and warm / cool (+/-3%) noise on plain ground only; soil 8% darker and damper within about two cells of water (the water field's mist channel); soil up to 22% desaturated and 4% darker within three cells of mapped Tiberium and veins (new R8 per-cell field, rolling 32-row check, rebuilt at most every 6 frames).

Estimated cost at 4K (estimates only): relief 0.10 to 0.18 ms, grass 0.05 to 0.10, Firestorm ground up to 0.05, tint and bleeding 0.06 to 0.12; total about 0.25 to 0.45 ms with all ground in view.

Files: code/gputerrain.cpp/.h, code/shaders/fs_gputerrain.sc (new sampler 5 and the ground block), generated shader headers, docs/gpu_ground_shading.md.


### GPU world view: combat effects layer, beams, gunfire, impacts, heat trails, Tiberium, filtering (2026-11-15; built, never run)

Requests: shader beams (lasers, railguns, disruptor, plasma, Firestorm), muzzle flashes, tracers by weapon, barrel smoke, hit feedback on vehicles and structures, sparks/smoke/fire, blood from kills, GDI air and Banshee heat trails, Tiberium particles and gas, texture filtering. GPU world view only. Nothing launched or seen. Details, every value, budgets, costs and limits: docs/gpu_combat_effects.md.

1. Shared layer (new code/gpucfx.*, shaders vs_cfx.sc / fs_cfx.sc / varying_cfx.def.sc): 15 procedural kinds, three lists (GROUND, WORLD, LIGHT) recorded per frame and drawn at gpupost's own points (one-line hooks in gpupost.cpp: begin, ground, world, light submits, shutdown); LIGHT list ends before the shroud and every interface layer. No new view. 12000 quads a frame at most.
2. Logic (new code/shaderfx.*): reads the simulation's objects and render-only events; visibility per point (local radar, mapped, not fogged) and per object (not VISUAL_HIDDEN). Hooks: laser.cpp Draw_It, techno.cpp Laser_Zap (render-only LaserDrawClass::FxStyle) and Fire_At (Weapon_Fired, replaces the muzzle puffs for the classes it draws), partsys.cpp (rail tag), wave.cpp (laser wave gain skipped), particle.cpp (rail coil glows, gas and smoke clouds), combat.cpp Explosion_Damage (Hit_Prepare / Object_Hit around Take_Damage; return value now kept), combatfx.cpp (its particles drawn by the shader kinds; Render and Clear calls), tactical.cpp (beam lights before GpuLight_End_Frame; Tiberium scan hook).
3. Groups A-E done as code (heat shimmer left out: needs a scene displacement kind). Group F: assessment table in the doc; fixed the final present to point sampling when 1:1 on GPU world view frames; sharp bilinear for the observer zoom proposed, not implemented.

Build ERRORS:0 (after waiting out another session's in-progress voxdrsys.cpp / unit.cpp errors, not touched here); shaders 90 outputs with --Werror; ctest 18/19 (netpacket only, as before).


### GPU architecture assessment; GPU voxels, steps 1 and 2 (2026-11-15, late; built, never run)

Requests: "Move voxel rendering to GPU if it was not already"; "look into whether Radiance Cascades and Isometric Deferred G-Buffer & Height Reconstruction make sense for us". GPU world view, true-colour frames only; view off, compare and parity frames run nothing new. Nothing launched, deployed or seen. Build ERRORS:0, shaders 90 outputs with --Werror (12 new compute outputs), ctest 18/19 (netpacket only). The voxeldraw test target had stopped compiling (an earlier `std::min` in voxlib.cpp under windows.h macros); fixed, it passes with unchanged goldens.

1. Assessment (new docs/gpu_architecture_assessment.md). G-buffer: adopt partially (one RGBA8 geometry target: normal, material, emissive/house bit; filled by terrain ramps and voxels only; SHP art stays a guess; about 33 MB and under 0.5 ms at 4K; migration in five steps that each keep the game working). Radiance Cascades: not for this game now (flat 2D occlusion against cliffs, walls and tall buildings; the direct lights are already shadowed and cheap); height-map ambient occlusion and a few spill lights proposed instead; a ground-plane, indirect-only prototype estimated at 2 to 3 weeks and 1 to 1.5 ms. Decisions listed for the user in both sections.
2. GPU voxels (new docs/gpu_voxels.md; code/gpuvoxel.*, shaders cs_voxkey/cs_voxtexel/cs_voxfill/cs_voxclear.sc, voxgpu_common.sh). Eligible vehicles (uncloaked, normally seen, not sinking, no light casters on them) and aircraft bodies are no longer rasterised or cached on the CPU: the CPU prepares the render as `VoxelDrawSystem::Render` does without walking a voxel (`Render_Gpu`), and four compute passes in the object view reproduce the CPU drawer's two-pixel splats at its 8.8 fixed-point positions in walk order (atomic max of a walk key), its shading tables, its pinhole fill and the turret composition, writing the true-colour twin's encoding into a reserved quadrant of the voxel page; the sprite pass draws it as before (same record kind, clip, depth, blend, light, weathering, hidden-object outline). Transforms (facing, slope, turret, barrel, recoil, HVA frame, aircraft attitude) are the CPU's own matrices. Anything refused falls back to the unchanged CPU path for that object in the same frame. Steps 3 to 5 of the brief (real depth, lighting from normals in the light pass, retiring the per-object workarounds) not done; plan in gpu_voxels.md section 7. Estimates: 16 MiB scratch plus 5 to 10 MB of section copies on the GPU, 0.2 to 0.5 ms GPU and 1.5 to 5 ms CPU table work for 200 vehicles (table memoising is a follow-up).

Files: code/gpuvoxel.h/.cpp (new), code/shaders/voxgpu_common.sh, cs_voxkey.sc, cs_voxtexel.sc, cs_voxfill.sc, cs_voxclear.sc (new), code/voxdrsys.h/.cpp, code/voxlib.cpp, code/techno.h/.cpp, code/unit.cpp, code/aircraft.cpp, code/gpusprite.h/.cpp, code/CMakeLists.txt, modernization/tools/build_shaders.ps1, modernization/tools/try_voxgpu_shaders.ps1 (new), modernization/tools/gpuvoxel_wrap_unit.ps1 (new, one-off); docs/gpu_architecture_assessment.md, docs/gpu_voxels.md (new).


### GPU world view: Orca jets, hover air cushion, light-vehicle dust, heat shimmer (2026-11-15, later; built, never run)

Follow-ups on the combat effects layer. GPU world view only; nothing launched or seen. Details and values: docs/gpu_combat_effects.md section 13.

1. Orca jets: the Orca fan blur discs (aircraft.cpp Draw_Rotors, its is_orca types: Orca, Orca bomber, ORCA-art types without rotors) are replaced in the GPU view by shader thrust plumes at the same hubs, down when hovering, leaning aft and longer with speed and climb, off when landed. Harpy rotor and transport/carryall rotor discs unchanged.
2. Hover air cushion: hoverfx.cpp hands the same call (strength, water, moving, facing) to a GROUND-list cushion shader instead of its shapes; on/off rules unchanged (unit.cpp not edited).
3. Dust trails for light vehicles (Wheel; Track with MaxSpeed >= 6; harvesters faint) on dry dirt, rough, beach, Tiberium and weeds; none on roads, water, ice, wet ground; faint on snow; capped 768 alive / 640 drawn.
4. Heat shimmer: scene-pass kind 5 (fs_worldfx_scene.sc, GpuPost_Fx_Scene_Heat) over fire particles, burning (red) vehicles and structures, exhausts, Orca jets and fresh explosions; at most 3 px; only where the source and its surroundings are seen; 64 a frame.

Files: code/shaderfx.cpp/.h, gpucfx.h, shaders/fs_cfx.sc, fs_worldfx_scene.sc, gpupost.cpp/.h, aircraft.cpp, hoverfx.cpp. Build ERRORS:0, shaders 90 outputs with --Werror, ctest 18/19 (netpacket only).


### GPU world view: hover air blast reworked, ground effects depth-tested (2026-11-15, later; built, never run)

Report from the user (Hover MLRS over water by a cliff): a drawn ring, dust-coloured over water, painted over the cliff. Details: docs/gpu_combat_effects.md 13.6.

1. Surface: decided from the cells (hull centre and eight screen sectors; water land type or a water/shore tile) instead of the caller's single-cell flag; shore tiles are typed beach/rough although mostly water, the likely cause. Per-sector blend: dust over land, waves over water.
2. Occlusion: depth calibrated from the terrain pass's depth at the surface under the hull (GpuTerrain_Ground_Depth, read-only); sectors at another height level masked. Same calibration now used by the blood stains (were untested) and light-vehicle dust (were uncalibrated).
3. No ring: fs_cfx.sc kind 16 rewritten as irregular dust clumps (land) or pressed water, foam, spray and a V wake (water); strength by lift, ground type, wetness and speed; capped 0.85 per pixel; under every sprite.

Files: code/shaderfx.cpp/.h, code/shaders/fs_cfx.sc. Build ERRORS:0 (after a locked Game.pdb retry), shaders 90 outputs with --Werror, ctest 18/19 (netpacket only).


### Material maps, partial G-buffer (ground), ambient darkening, spill light (2026-11-15, evening; built, never run)

Requests: the user's decisions on the architecture assessment (partial G-buffer: yes; ambient darkening and coloured spill: yes; buildings lit through the generated light maps, not a proxy box; vehicles not to change in this run). GPU world view only; nothing launched, deployed or seen. Details, every value, guarantees, costs and limits: docs/gpu_material_maps.md.

1. Maps assessed (doc section 1): normals medium on buildings, low on infantry and tiles (tile pillows would seam); AO mostly weak; emissive finds real lamps but also house colour, magenta and red panels and red clothing (filtered in the bake: small hot spots only, no house colour, none on infantry); height unused.
2. Bake tool (new modernization/tools/matbake/): imports the other session's inference unchanged with the review parameters; every frame of buildings (all theatre variants), their art.ini anims, infantry, terrain objects and non-Tiberium overlays; MATP packs keyed by file name and frame (as the TC32 sidecars), compressed with ntdll XPRESS_HUFF; full bake 676 SHPs / 23,331 frames in about 6 s, 13.2 MB on disk (53.5 MB raw) in C:\Westwood\SUN\MatMaps\. Preview sheet tools/matbake/preview/buildings_lit_preview.png with the shader's maths.
3. G-buffer: RGBA8 second attachment in a terrain-only framebuffer sharing the world colour and depth; terrain writes ramp normal (game corner table) + luminance relief, material 1 and a depth-key check byte; the light pass (sampler 6) scales each light's added weight by the normal response relative to flat ground (exactly 1 on flat ground). Tiles keep the shader's relief derivation (baked tile maps not used).
4. Sprites: loader (code/gpumaterial.*, hooked beside the TC32 sidecar registry) and the light-pass material factor for structures, infantry and objects are in; the sprite pass does not write the G-buffer yet (gpusprite.* was reserved for another agent until 13:57; the object view is shared with gpupost/gpucfx programs that write no second output, so it needs its own material view and a view renumbering), so buildings, infantry and objects look as before. Design for the remaining steps in doc section 4.
5. Ambient darkening (per-cell concavity of the occluder heights, blurred, at most 10 %, ground only, not water) and spill lights (Tiberium patches, burning vehicles and structures, Firestorm walls; added after objects so units are not lit; at most 96). Structures that are VISUAL_HIDDEN are now left out of the occluder map (they could be outlined by shadows, and now by the darkening).
6. Vehicles: untouched.

Files: code/gpumaterial.h/.cpp (new), code/gputerrain.cpp/.h, code/shaders/fs_gputerrain.sc, code/gpulight.cpp, code/shaders/fs_worldlight.sc, code/tactical.cpp, code/tc_engine_glue.cpp; modernization/tools/matbake/ (new); docs/gpu_material_maps.md (new). Build ERRORS:0, shaders 90 outputs with --Werror, ctest 18/19 (netpacket only, as before).

### GPU world view: swaying trees, waterfall streaks, veins and veinhole (2026-11-15, night; built, never run)

Requests: foliage moved by wind, falling streaks on waterfalls, veinhole breathing and vein pulse/growth/wither. GPU world view only; nothing launched, deployed or seen. Details, every value, rules, costs and limits: docs/gpu_foliage_veins.md.

1. Shared plumbing: sprite records carry a small effect tag (kind in the existing p2.w, three numbers and the image size in texel 8; no new texel, 0 bytes per sprite) set by the draw call sites (terrain.cpp, anim.cpp, cell.cpp, vein.cpp) via code/spritefx.*; the effects run in fs_gpusprite.sc under the lights, grade, shroud and interface. Look values: one struct per effect in code/spritefx.h.
2. Foliage: terrain types that are flammable, not animated, not Tiberium spawners, not the veinhole tree, not water bound and not mutated flora sway (TREE01..25); sheared from a fixed foot, gust wave along the weather wind, stronger in storms, still when paused; shadow stays still; depth write kept (union footprint).
3. Waterfalls: attached animations of the four waterfall tile sets get downward streaks, foam at lip and foot, rain boost. Halo can brighten adjacent rock.
4. Veins: outward pulse, sheen (night stronger), creep-in on appearing/advancing cells, dead patches darken/shrink and removed cells fade as ghosts, agitation from IsAnimAttached. Veinhole breathes, quickens when hit or puffing. Simulation read only.

Files: code/spritefx.h/.cpp (new), code/gpusprite.h/.cpp, code/shaders/fs_gpusprite.sc, code/terrain.cpp, code/anim.cpp, code/cell.cpp, code/vein.cpp; docs/gpu_foliage_veins.md (new), docs/gpu_water_stealth.md (3.5 note). Build ERRORS:0, shaders 90 outputs with --Werror, ctest 18/19 (netpacket only, as before).


Addendum 2026-11-15 (EM pulse): the same rings are drawn for the EM Pulse Cannon. While an EM pulse is being aimed (Map.IsTargettingMode is the EM pulse) every powered cannon of the player's own gets a circle of its weapon Range in whole cells (40), centred on its position cell; otherwise each selected powered cannon does. That is the cursor's own test (SuperWeaponTypeClass::What_Action, suprtype.cpp), which is the only range check: out-of-range clicks produce no event and SuperClass::Place does not re-test. A faint tint of the union of the ranges is drawn while aiming, and a faint circle of the warhead Spread (11 cells) at the cursor when the cursor cell is accepted. No other super weapon has a launcher-relative range. Artillery now: only deploy-to-fire vehicles and their deployed structures (Hover MLRS and Reaper dropped), outer ring capped at the rules Range (18). Details: docs/range_rings.md.

### 2026-11-20: high bridge decks dropped between game ticks (commit 8b804312; built 0.2.19, not run)

User report after the 0.2.18 deploy: "Bridges are flickering again". Cause (proven in code and in the session log, not yet seen in a capture; `_triage/z21-bridge-flicker-diagnosis.md`): `CellClass::Draw_Overlay` drew a high bridge deck at most once per game tick (guard on `Frame`, `Map.Redraws` and the clip rectangle), which was harmless while only the CPU tile cache drew it. The GPU world view clears its sprite records every render (`GpuSprite_Begin_Frame`), so on every frame drawn between two ticks (game speed above 0 renders at the display rate) the deck was not recorded; the ground showed through for that frame, the deck shadow stayed and lights on the deck jumped to the ground. The save of `GameSpeed=1` at 00:37:41 in the 0.2.18 session is what exposed it. Fix: the guard in `code/cell.cpp` is bypassed when `GpuSprite_Skip_Cpu` is set, so the deck is recorded on every GPU view render; the classic view keeps the guard. Render-only. To check in play: a fog-of-war game (a fogged high deck may be recorded twice; fallback is `Map.Increment_Redraw_Counter()` in the world-view branch of `gscreen.cpp`) and a rare blink at game speed 0.

### 2026-11-20: smooth vehicles, GPU voxel images drawn at 2x and averaged (h22-voxel-supersample; built 0.2.21, not run)

Following the voxel remodel study and the user's "Conversely, we can probably do the rescales": every GPU
voxel job is also drawn at 2x (splat 4 x 2, pinhole fill reaching 2 pixels) into its own scratch and onto a
4096 x 2048 hi page; the sprite pass takes each opaque vehicle pixel's colour as the mean of the drawn texels
of its 2 x 2 block, shaded like the 1x texel. The 1x image is still made and keeps coverage, depth, normals and
the light pass. Options > Video > Quality "Smooth vehicles", `[Video] VoxelSupersample=yes`, Modern HD look only;
off is the old picture bit for bit. 64 MiB while on. Zoom-scale rendering (one rendered pixel per screen pixel
under the observer zoom) is not done: the zoom magnifies the finished scene. Details: gpu_voxels.md section 11.

### 2026-11-20: build 0.2.21 (engine commit c4b0abb7; built and deployed, not run)

Carries the smooth vehicles entry above, a fix for the dots that crawled through light reflected on wet pavement and in crater puddles (an even sheen with broad still patches now, no sliding rain shimmer), and four-turbine Carryall and Orca Transport (no rotor shapes or blur discs; four Orca-style jet hubs per craft in the GPU view, `gpu_combat_effects.md` 13.1). Not done: rescaled 2x vehicle models (`h22-voxel-rescale.md`; need a density-sized 2x splat, an unfattened outline and the VoxelCenter, MaxSize and rotor-detection fixes), and the Orca Fighter's jet hubs still sit 72 leptons out against its fans' 41.
