# Performance review (2026-11-15, read-only)

Nothing was edited, built, launched or benchmarked. Sources: the working tree under
`C:\Westwood\SUN\OpenTS-src\code`, the logs in `C:\Westwood\SUN\Debug` (all three newest runs use
the same `Game.exe`, deployed 19:44:58, commit 9121f727 modified), the crash report
`Exceptions\exception-20261115-182959-29940`, and the earlier analyses in `modernization\docs`.

Labels: **measured** = read from a log line; **read** = the code says so; **reasoned** = an estimate
from code and arithmetic, not measured.

Project goals used as the yardstick (`Claude Context\TibSun Definitive\areas\tiberian-sun-modernization.md`):
native 3840x2160 with no resolution scaling (line 10), GPU world view as the default and the
target of all graphics work (lines 99, 101), rendering must never slow game speed (line 9), new
features on by default (line 7), true 32-bit colour (line 60), nothing gameplay-related on the GPU
(line 103), RTX 4090 / 96 GB, 32-bit process.

## 0. Units and measurement caveats

- **One BENCH tick is 16 TSC cycles (read).** `PentiumTimerClass` returns `(lo >> 4) | (hi << 28)`
  (bench.h:45). The TSC runs at 4.2 GHz, so **262,500 ticks = 1 ms**. Verified (measured): the two
  single-frame windows printed at map start give 3 x `tactical` / `tac_frame` = 262,496 ticks/ms
  (`DEBUG_15-11-2026_20-19-56.LOG` lines 464-465) and 262,491 (`DEBUG_15-11-2026_20-08-26.LOG`
  line 230 and its frame_split line). Across 132 steady windows the same ratio scatters 235k-323k
  because of the next point.
- **BENCH tick fields are running means that are never reset (read).** `Benchmark::End` keeps the
  last up to 256 events and then decays the sum by 1/256 per event (bench.cpp:127-140, bench.h:79);
  `Value()` is sum / count (bench.cpp:177). Only `glow_gather`, `glow_pixels`, `upload` and
  `submit` are reset per window (gscreen.cpp:786-789). So `gscreen`, `blit`, `tactical`, `shroud`
  etc. lag the window and carry load-time outliers: the 549 ms first frame (20-19-56 line 464) still
  inflates `gscreen` to 15.9 ms in the next window, above that window's whole frame period of
  12.5 ms (line 471). Use the `frame_split` fields (steady_clock, reset each window,
  gscreen.cpp:98-120, 760-781) and `framems` for timings; use the tick fields for proportions.
- **Per-call versus per-frame (read).** `Tactical::Render` runs three times a frame
  (gscreen.cpp:583-590); `tactical` is the per-call mean, `tac_frame` the per-frame sum. `ai` wraps
  one object's AI (logic.cpp:405), `findpath` one path search (findpath.cpp:128): neither is a
  per-frame total, and no total simulation timer exists.
- **`framems` is the simulation tick period** (sampled once per `Frame` change,
  gscreen.cpp:662-701), averaged over 128 ticks; windows with a pause or the options menu show
  350-1260 ms (20-19-56 lines 584, 872, 1205; 20-08-26 lines 303, 327) and are excluded below.
- **`gpu=` is one frame's GPU time**, the last frame of the window (bgfxbackend.cpp:3056-3058), not a mean.
- The shell logs a frame only when it takes over 30 ms (shellscreen.cpp:315) and the main menu only
  over 60 ms (shellmenu.cpp:1087), so shell figures describe the slow frames, not all frames.

## 1. Where the time goes today

### 1(a) Shell menus

| Screen (20-19-56 log) | Frames logged | Total | background | drawing | convert | present | timed draw calls inside "drawing" |
|---|---|---|---|---|---|---|---|
| World Domination Tour map, first screen (lines 142-171) | 30 | 31-36 ms steady | 2 | 15-18 | 6 | 6-7 | text 1.0 + fills 5 + shapes 8-9 ms |
| WDT, second screen (lines 174-263) | 90 | 43-50 ms | 1 | 31-38 | 6 | 5 | text 1.1 + fills 3.3 + shapes 5.0 + images 0.2 = about 10 ms |
| Skirmish setup with live map preview (lines 266-317) | 11 | 30-32 ms | 1 | 18-20 | 6 | 5 | fills 10.5-11.9 ms |
| Same, after the match (lines 1537-1645) | 109 | 31-68 ms | 1-8 | 16-52 | 3-6 | 6-7 | |

Why the menu is that slow (read):

1. **The whole 4K screen is software-rendered and re-sent on every animated frame.** A dirty
   frame copies a 33 MB grid or backdrop into the 32-bit canvas (shellscreen.cpp:266-286,
   "background" 1-2 ms), draws the page with GDI+ and the canvas helpers (shellscreen.cpp:291-295),
   converts all 8.3M pixels to 16-bit (`Copy_To_16`, shelldraw.cpp:1044-1067, "convert" 6 ms), then
   copies them into `HiddenSurface` and presents (shellscreen.cpp:304-305, "present" 5 ms). About
   12 ms of every animated frame is fixed overhead before anything is drawn.
2. **About 23-28 ms of "drawing" on the WDT screen is in no timer.** The timed categories add up to
   about 10 ms of 31-38 ms. The WDT screen draws the Earth map (`WdtScreenClass::Earth_Focus`,
   shellmapsel.cpp:3045). `EarthViewClass::Draw_Earth` (shellmapsel.cpp:1951-2052) is not timed; it
   re-rasterises the full 3840x2160 Earth whenever the camera, hover or selection changes
   (shellmapsel.cpp:1964-1965), creating and joining up to eight new `std::thread`s every such
   frame (2036-2048), and always memcpys 33 MB into the canvas (2051). This is the most likely home
   of the missing time (reasoned; a timer would confirm it, section 4).
3. The skirmish setup's 11 ms of fills is the live preview panel (fills 10.5-11.9 ms versus
   3-5 ms elsewhere, lines 266-317).
4. The output is 16-bit 565 (`Copy_To_16`, shelldraw.cpp:1053-1058), so the menus are not true
   32-bit colour either.

Frame rate: 20-32 fps on the WDT and skirmish screens (measured). The main menu is under 60 ms
except while loading feed movies (`slow pass 224 ms, preview 204`, line 122).

### 1(b) Typical skirmish view at 4K, GPU world view on

`DEBUG_15-11-2026_20-19-56.LOG`, random map, 1 vs 1 AI, line 1032-1033 (a representative middle
window; the 132-window session mean is framems 16.2, tac_frame 9.6, frame_call 6.2, gpu 2.15):

| Part (per frame) | ms | Source |
|---|---|---|
| Tick period (`framems`) | 14.94 (p99 23.8) | measured |
| Tactical, three passes (`tac_frame`) | 7.44 | measured |
|  of which shroud pass | about 2.2 | `shroud=588369` ticks, per call, one call per frame |
|  of which glow/light gathering | about 0.4 | `glow=108637` |
|  of which objects (per call) | about 0.4 | `objects=101314` |
|  of which weather, combat effects | about 0.05, 0.12 | `weather`, `combatfx=32718` |
|  remainder: cell walk, sprite recording, `GpuTerrain_Prepare`, light lists | about 4.3 | by subtraction (reasoned) |
| `bgfx::frame()` (`frame_call`) | 5.65 | measured; one per present, 128 presents |
| Sidebar, radar, HUD (`gs_drawit`) | 0.39 | measured |
| Interface draw and close | 0.05 | measured |
| Everything else: input, `Logic.AI()`, queue, audio service | about 1.4 | 14.94 - 7.44 - 5.65 - 0.44 (reasoned) |
| GPU time (one frame) | 2.21 | measured |

Achieved: 67 ticks/s in this window; "Average FPS = 58" for the whole run (20-19-56 line 1522).

### 1(c) Heavy views

| Scene | framems | tac_frame | of which shroud | frame_call | gpu | ticks/s | Source |
|---|---|---|---|---|---|---|---|
| Same skirmish, battle (fxlive 41, 2500 sprite records, 12 GPU voxel jobs/frame) | 29.07 (p99 37.9) | 14.49 | 3.5 | 10.54 | 3.54 | 34 | 20-19-56 lines 1158-1159, 1459, 1475 |
| XCAPADES.MAP skirmish, opening | 29.73 (p99 34.2) | 22.71 | **13.6** | 5.67 | 1.98 | 34 | 20-08-26 lines 260-261 |
| XCAPADES.MAP, same exe, other run | 19.6-20.9 | 11.7-13.3 | 4.9-5.3 | 4.3-6.2 | 1.4-2.4 | 48-51 | `DEBUG_15-11-2026_20-02-52.LOG` lines 237-353 |
| Lighting-table overflow (older build, 1024 slots) | 14.3 ms tactical, 14.7 ms frame_call | | | 14.69 | | | `DEBUG_15-11-2026_14-12-16.LOG` lines 1775-1788 |

Average FPS of the XCAPADES run: 29 (20-08-26 line 426). Weather was light in all of these
(`weather` 0.01-0.38 ms); no log has a heavy ion-storm window with the current exe.

The 14:18 overflow window is the worst upload case on record: at the first frame
`lut_uploads=1025 lut_kb=64768 drawers=1024 no_slot=2899` (line 1775), then sprites lost
147,000-195,000 records per 256 frames to `no_table` with `slots_peak=252/252` (lines 1788-1813).
The terrain table has since been raised to 2048 slots (gputerrain.cpp:111).

### 1(d) CPU-bound or GPU-bound

**CPU-bound, single thread.** GPU time is 1-4 ms in every window (measured) against 15-30 ms
ticks, so the RTX 4090 idles about 85 % of the time. The frame is three serial CPU blocks:

1. **The tactical walk (6-23 ms).** In the GPU world view the CPU still redraws the whole tactical
   view every frame to record it: `fullredraw=128` in every window (all logs), forced by
   gscreen.cpp:543-555. The terrain instances are rebuilt from scratch every frame even when the
   camera has not moved: `tiles=8985 inst_kb=512` identical in every `GPUTERRAIN_STATS` line from
   frame 1799 to frame 16197 (20-19-56 lines 589-1441).
2. **`bgfx::frame()` (4-11 ms).** bgfx runs single-threaded (`renderFrame` before `init`,
   bgfxbackend.cpp:2046-2047), so the D3D12 backend records and submits every command inside this
   call on the game thread (bgfxbackend.cpp:3049). It grows with the battle (5.6 to 10.5 ms) while
   GPU time stays at 2-3.5 ms, so it is CPU work in bgfx/driver, not a wait for the GPU (reasoned;
   bgfx's own `waitRender`/`numDraw` statistics are not logged, section 4).
3. Simulation plus input: about 0.5-1.5 ms (reasoned by subtraction; also
   gamespeed_gpu_impact.md section 1). Path searches cost 0.02-0.15 ms each
   (`findpath=4000-38000` ticks); the count per frame is unknown.

### 1(e) Is game speed affected by render cost today? Yes, directly.

- Single player and skirmish run with `GameSpeed=0` (log line 61; `SUN.INI` line 17).
  `Main_Loop` sets `FrameTimer = Options.GameSpeed` (mainloop.cpp:394) and with 0 there is no
  pacing at all (comment mainloop.cpp:397-400): one mandatory `Map.Render()` (mainloop.cpp:433)
  then one `Logic.AI()` (459) per tick. Tick rate = frame rate.
- Evidence: in one session and one map the tick period goes from 7.35 ms (20-19-56 line 478,
  136 ticks/s) to 29.07 ms (line 1158, 34 ticks/s) as the battle grows. XCAPADES ran at 34 ticks/s
  from its first window (20-08-26 line 260) where the random map ran at 55-80. Units, build timers
  and harvesters therefore move up to four times slower in wall time in heavy scenes than in light
  ones, and faster than the 60 ticks/s multiplayer cap in light ones.
- With `GameSpeed>=1` the render is still inside the tick and there is no catch-up
  (gamespeed_gpu_impact.md section 2.1), so a 29 ms frame would slow a 60 ticks/s game to 34.
- Multiplayer: `ProcessTicks` is measured from before `Map.Render` to after `Logic.AI()`
  (mainloop.cpp:470), so every client's render cost enters the lockstep speed calculation.

This is the largest conflict with the goals in the whole review: the goal "rendering changes must
never slow game speed" is not met today, independent of any optimisation.

## 2. Optimisation candidates

Ranked by value for the goals (gain, then risk). "Sim" = touches simulation or pacing.

| # | Candidate | Where | Expected gain (basis) | Risk: correctness / pixels / determinism | Effort | Effect on goals |
|---|---|---|---|---|---|---|
| 1 | **Fixed simulation rate decoupled from render** (a `SimHz`-style cap, millisecond timer, render skipped on late ticks with a floor such as every 4th tick) | mainloop.cpp:394-400, `Sync_Delay` (853-900) | Game speed becomes constant: today 34-136 ticks/s (measured). Frame cost no longer changes play speed | Sim pacing changes by design; pixels none; determinism unaffected if render-only state (`ShadowFrame`/`FogFrame`, below) is still computed every tick | Medium | Directly delivers "never slow game speed". Needs one user decision: the rate (60 matches multiplayer). Sim: yes (pacing only) |
| 2 | **Shroud pass only for changed cells** | `Tactical::Render_Shroud` tactical.cpp:2876-2930; `Draw_Shroud` per cell | 1.5-3.5 ms (random map) to 4.9-13.6 ms (XCAPADES) per frame, measured as the current cost; reasoned 70-95 % of it recoverable | The pass also computes `CellClass::ShadowFrame`/`FogFrame`, which are saved (ROADMAP.md "Must keep"): a missed change is a save/CRC difference. Pixels unchanged if exact | Medium | No visual change. Sim-adjacent state: verify with the frame checksum harness (gscreen.cpp:129-193) |
| 3 | **Log bgfx statistics and split `frame_call`** before touching it | bgfxbackend.cpp:3047-3058 | 0 ms itself; tells whether 4-11 ms is draw submission, texture updates or waiting | None | Small | Needed to choose between #4, #5, #8 |
| 4 | **bgfx render thread** (multi-threaded bgfx: `frame()` hands off, the render thread submits while the game builds the next tick) | bgfxbackend.cpp:2046-2047, 3049; every `makeRef` user | Up to the smaller of tactical walk and frame_call: about 4-10 ms per frame wall time (reasoned from 1(b)/1(c)) | Lifetime: buffers passed by reference (composite bands, bgfxbackend.cpp:2255-2270 per gpu_frametime_investigation.md) and sprite records must outlive one frame; one frame of extra latency; pixels none; determinism none | Large | Biggest render-side gain without visual change. Keeps everything on the GPU path |
| 5 | **Per-frame upload arena in bgfx D3D12** (replace the committed upload resource per `updateTexture2D`) | third-party renderer_d3d12.cpp:6452 (gpu_frametime_investigation.md section 2) | About 0.2 ms per update; 3-6 updates per frame in the world view: 0.6-1.2 ms; much more during atlas fill and relights (the 14:18 window had 1025 LUT uploads in one frame) | Third-party patch; reuse-before-fence bugs show as flicker. Uses persistent address space (an upload arena of 32-64 MB is mapped into the 32-bit process) | Medium | No visual change. Removes relight and atlas-fill spikes |
| 6 | **Retained terrain instances** (rebuild only on scroll, relight, tile or overlay change) | `GpuTerrain_Prepare` and the instance build, gputerrain.cpp:3100-3480; buffer update 3718 | Reasoned 1-3 ms: 9,000-18,000 instances of 48 bytes (gputerrain.cpp:126-131) rebuilt and copied every frame, `inst_kb` 512-1039 | Stale tile if a writer is missed (the reason it was deferred, dx12_gpu_plan.md lines 1695-1701). Pixels identical when correct | Large | No visual change |
| 7 | **Retained sprite records for static objects** (buildings, overlays, terrain objects; stop the forced full CPU redraw) | gscreen.cpp:543-555; gpusprite.cpp record building | Most of the 4-9 ms walk remainder (reasoned from 1(b) and dx12_gpu_plan.md lines 1688-1693) | Same stale-object risk as #6, larger surface; per-frame animation state must still be re-recorded | Large | No visual change. Structural; do after #6 proves the change-signal approach |
| 8 | **Merge the material pass into the object pass** (one submission writing colour and G-buffer through multiple render targets) | gpusprite.cpp:4084-4139 (the world batches are submitted a second time into `VIEW_MATERIAL`) | Halves sprite batch submissions inside `frame_call`; reasoned 0.5-2 ms, depends on draw count (#3 first) | The second pass uses depth EQUAL; merging changes when material texels are written relative to depth. Pixels must be compared | Medium | No visual change if exact |
| 9 | **Cell tint in the shader instead of one colour table per tint** | gputerrain.cpp:108-113 (2048 slots, 4096x8192 texels: 64 MB 565 + 128 MB BGRA8), `Get_Drawer_Slot` 1867-1960; sprite tables (252 slots, gpusprite LOSS lines) | Removes up to 192 MB of VRAM tables and the per-relight table uploads (64 MB in one frame at 14:18, measured); ends `no_slot`/`no_table` losses. Steady-state gain near 0 ms | Must reproduce `LightConvertClass` tint and intensity quantisation exactly or lit terrain shifts by a level; moderate pixel risk | Large | Better true-colour path (tint applied to 32-bit colour). No sim |
| 10 | **Shell: present the 32-bit canvas directly** (skip `Copy_To_16` and the 565 copy) | shellscreen.cpp:297-305; shelldraw.cpp:1044-1067 | 6 ms "convert" plus part of the 5 ms present per animated frame (measured fields) | Pixel output changes from 565 to 8-8-8 (an improvement) | Small-medium | Meets true 32-bit in menus; no sim |
| 11 | **Shell Earth view: persistent workers and a timer** | shellmapsel.cpp:2036-2048 | Thread creation costs about 0.05-0.2 ms per thread per frame (reasoned); the larger gain needs the timer to show how much of the 23-28 ms is the re-raster | None to pixels | Small | No visual change |
| 12 | **Shell Earth view on the GPU** (draw the Earth texture and territory overlay as a quad pass) | shellmapsel.cpp:1951-2052 | Most of the untimed 23-28 ms on WDT screens (reasoned) | New shader; pixel differences in coast and border anti-aliasing | Medium | Fits "all graphical work targets the GPU" |
| 13 | **Turreted vehicles on the GPU voxel path** | `[GPUVOXEL] turret compositor translation is not identity` (20-19-56 line 469) | 768 CPU voxel renders per 128 frames (6 per frame, line 1153); `objects` is 0.4-0.55 ms per call (reasoned 0.5-1.5 ms per frame in battles) | Turret placement must match the CPU compositor | Medium | Consistent lighting with the per-pixel vehicle lighting; no sim |
| 14 | **Sprite translator hashing by generation instead of content** | gpusprite.cpp:1501-1515 (lit rows), 1309 (frames) | 180-385 KB hashed per frame normally, 1794 KB at worst (`DEBUG_15-11-2026_14-55-00.LOG` line 2243); at about 4 GB/s that is 0.05-0.45 ms (reasoned) | A missed generation bump shows stale colours | Small-medium | No visual change. Low priority |
| 15 | **Grow the terrain colour table on demand** instead of allocating 2048 slots up front | gputerrain.cpp:111-113, 2485 | VRAM only (192 MB reserved while 1-23 slots are used in current logs: `drawers=1..23`); 0 ms | Resizing needs a copy of live slots | Small | Neutral; becomes moot with #9 |
| 16 | **Remove the placeholder frame graph calls** | bgfxbackend.cpp:2938-2948, 2979-2987 (`RhiFrameGraph::ExecutePass` only writes fixed numbers, modernization\src\subsystems\rhi_framegraph.cpp:139-158) | Under 0.01 ms (reasoned) | None | Trivial | Removes fake timings that could mislead later profiling |
| 17 | **Upload the CPU overlay as BGRA8, not 565** | `Present texture is 3840x2160 B5G6R5` (log line 37); `Video_Frame_Is_565` (gscreen.cpp:737) | Costs, not saves: about +0.8-1.2 MB per present (`cupload_kb` 773-1228 doubles); reasoned under 0.3 ms with #5 | Pixels: interface and text gain colour depth | Small-medium | Required by the true 32-bit goal; listed so the cost is known |
| 18 | **Early-Z for sprites that need no per-pixel depth** | fs_gpusprite.sc writes `gl_FragDepth` on most paths (lines 436-773) | GPU only; GPU is 1-4 ms of 15-30 ms. Gain under 0.5 ms GPU and 0 ms frame time (reasoned) | Depth order bugs | Medium | Not worth now (section 3) |
| 19 | **Merge full-screen passes** (world show, haze, post, overlays, present: views 6-20, bgfxbackend.cpp:59-78) | gpupost.cpp, bgfxbackend.cpp | Each 4K full-screen pass costs roughly 0.05-0.2 ms on a 4090 (reasoned); 0 ms frame time while CPU-bound | Ordering of weather grade versus interface (bgfxbackend.cpp:52-58) | Medium | Not worth now |
| 20 | **Light tile culling** | already present: 64-pixel tiles, at most 64 lights and 32 casters per tile (gpulight.h:106, 166-167; fs_worldlight.sc:341, 606) | n/a | n/a | n/a | No action; monitor lights per tile (section 4) |
| 21 | **64-bit build** | whole tree; one commented-out `__asm` only (keyboard.cpp:75); pointer-packing keys such as gpusprite.cpp:1284 | Address space 4 GB to effectively unlimited; speed roughly neutral | Saves, ABI, layout-sensitive structures and the hash keys that assume 32-bit pointers need an audit; determinism needs a CRC run against the 32-bit build | Very large | Not needed yet: 1.3-2.1 GB in use (measured). Revisit when `vmem` passes about 3 GB |
| 22 | **Resolution scaling, dynamic resolution, lower internal 4K** | n/a | Large GPU gain, but the GPU is not the bottleneck | n/a | n/a | Conflicts with the native 4K goal. Do not do |
| 23 | **Throttling path searches, AI scans or the new reachability checks** | foot.cpp:1484-1500 (every 15 ticks, `APPROACH_REPLAN_FRAMES`, foot.h:198; up to 65x65 zone lookups, foot.cpp:1115-1126); healer escort pass over all `Feet` (foot.cpp:981-996) | Reasoned under 0.1 ms per frame for 100 chasers; the zone test exits early when the target is in the same zone (foot.cpp:1111) | Changing sim results breaks lockstep and replays | n/a | Not worth doing: tiny gain, touches simulation |

## 3. Recommended plan

### Do now (safe, clear gain or clear information, no visual change)

1. **Logging gaps from section 4** (frame_call split with bgfx statistics, a simulation timer,
   per-pass tactical and shroud cell counts, a timer around `Draw_Earth`, resettable benches).
   Every later decision depends on them. Logging only.
2. **Shell Earth view: persistent worker threads and the timer** (#11). No pixel change.
3. **Remove the placeholder frame graph calls** (#16).
4. **Decide the simulation rate** with the user (one question: "fixed 60 ticks/s, the multiplayer
   rate, for skirmish and campaign?") so #1 can start. The code change itself is in "do next"
   because it needs a test pass, but the decision costs nothing and blocks nothing else.

### Do next (needs a measurement or a design decision first)

| Item | What to measure or decide first | How |
|---|---|---|
| #1 fixed simulation rate | The rate; then confirm the late-tick render skip keeps `ShadowFrame`/`FogFrame` and selection lists correct | Frame checksum harness (`FCRC` lines, gscreen.cpp:191) on a recorded game with skips forced on and off: `sim=` must match |
| #2 shroud pass | Cells visited and cells changed per pass; why the same map costs 5 ms in one run and 13.6 ms in another | New per-window counters (section 4) on XCAPADES with shroud on and off |
| #4 bgfx render thread / #5 upload arena / #8 pass merge | What `frame_call` is made of | bgfx `Stats`: `cpuTimeFrame`, `waitRender`, `waitSubmit`, `numDraw`, `numBlit`, texture updates per frame (section 4) |
| #6 retained terrain | Time of `GpuTerrain_Prepare` alone | A bench around it; the static-camera evidence (identical `tiles`/`inst_kb` for 14,400 frames) already shows the waste |
| #9 tint in shader | Whether the shader can reproduce `LightConvertClass` exactly | Offline: render all drawers of one theater both ways and diff the tables; no game run |
| #10 / #12 shell | Size of the Earth re-raster | The `Draw_Earth` timer from "do now" |
| #13 turreted voxels | Fraction of `objects` time spent in CPU voxel renders | A counter of CPU voxel render time per window |

Benchmark runs to ask the user to approve (one batch, after the logging lands; about 15 minutes
of play in total):

1. Random map, same seed, camera still for 60 s then a scripted battle (the spawner benchmark mode,
   `Spawner_Benchmark_Frames`, mainloop.cpp:414), GPU world view on. Baseline for everything.
2. XCAPADES.MAP, shroud on, then the same with shroud off (to attribute the 5-14 ms shroud pass).
3. A map with an ion storm and many lamps (relight and table-upload spikes; `relightms`,
   `lut_uploads`, `frame_call` p99).
4. Shell: 30 s idle on the WDT screen, then 30 s of hovering territories (Earth re-raster cost).
5. Once #1 exists: run 1 again at the chosen rate, checking ticks/s stays fixed while frame time varies.

### Leave

- #18 early-Z and #19 pass merging: GPU time is 1-4 ms of a 15-30 ms CPU-bound frame; nothing
  visible would change until the CPU side drops below about 5 ms.
- #20 light tile culling: already implemented.
- #21 64-bit build: large risk to saves and determinism for headroom that is not needed yet.
- #22 any resolution scaling: conflicts with native 4K.
- #23 simulation throttles: small gain, lockstep risk.
- #14 hashing changes: small gain; revisit only if the hashed volume grows past about 2 MB per frame.

## 4. Monitoring: what the logs lack

| Gap | Small addition | Where |
|---|---|---|
| No total simulation time; `ai`/`findpath` are per-call means | `sim_ms` (steady_clock around `Logic.AI()` + `Queue_AI()`), plus call counts for findpath and AI | mainloop.cpp:459, frame_split line in gscreen.cpp:765 |
| `frame_call` is one number | bgfx `getStats()`: `cpuTimeFrame`, `waitRender`, `waitSubmit`, `numDraw`, `numCompute`, `numBlit`, `textureMemoryUsed`, `rtMemoryUsed`, transient buffer use; count of `updateTexture2D` calls and bytes per frame | bgfxbackend.cpp:3056 |
| Tick fields are lagging running means with load outliers | Reset all benches at each BENCH print (as gscreen.cpp:786-789 already does for four of them) | gscreen.cpp:782-789 |
| `gpu=` is one frame | Window mean and max of the GPU time | bgfxbackend.cpp:3057-3058 |
| No per-pass tactical time | `tac_pan`, `tac_bg`, `tac_fg` in frame_split | gscreen.cpp:583-591 |
| Shroud cost not explained | Cells visited, cells whose `ShadowFrame`/`FogFrame` changed, per window | tactical.cpp:2876-2930 |
| No tick-rate figure | `ticks_per_s` and `overruns` (ticks that exceeded the chosen slot) once #1 exists; until then 1000/framems | mainloop.cpp |
| Shell: Earth re-raster and preview untimed | Add `earth` and `preview` to `Shell_Draw_Profile` | shellmapsel.cpp:1951, shelldraw.cpp:1085 |
| Main menu frames under 60 ms invisible | Lower the threshold to 30 ms or log a once-per-second mean | shellmenu.cpp:1087 |
| Light pass load not visible | Max and mean lights per 64-px tile, casters per tile, tiles at the 64-light cap | gpulight.cpp:882-930 |
| Address space only as one number | Largest free block (fragmentation) beside `vmem`, at map load and every window | gscreen.cpp:703-708 |
| Audio cost unknown | Time in the spatial mixer callback per second and voices active | audio engine (no timer exists) |
| Load phases only by timestamp | One line per load with map generation, scenario read, first frame (atlas fill) times | already derivable: random map generation 1.3 s (20-19-56 lines 265-321), scenario load to first frame 0.9 s (lines 331-464); first frame 218-370 ms with 1225-1256 atlas uploads (lines 462, 20-08-26 line 228) |

## 5. Risks to watch as features are added

1. **Per-frame CPU cost that grows with units.** The forced full walk (gscreen.cpp:543-555) means
   every sprite record, light, caster and voxel job is rebuilt each frame: records went from
   1,800 to 2,500 and `frame_call` from 5.6 to 10.5 ms in one game (20-19-56 lines 475, 1459,
   1158-1159). Each new per-object effect (lights, shadows, dust, hit feedback) adds to both the walk
   and the submission. Until #1 lands, every added millisecond also slows the game.
2. **Game speed coupling.** Until the simulation rate is fixed (#1), any visual feature switched on
   by default lowers ticks/s in heavy scenes. Measure ticks/s, not only frame time.
3. **Address space in the 32-bit process.** 1.3-1.8 GB in steady play, 2.08 GB at map start
   (20-19-56 line 464), 1887 MB free of 4095 MB at the 18:29 crash (`except.txt` line 211).
   Known budgets: voxel cache 24 MB and GPU voxel scratch 24 MB (log line 461), shell text masks up
   to 48 MB (shelldraw.cpp `TEXT_MASK_BUDGET`), several 33 MB shell canvases at 4K
   (`Canvas`, `GridPixels`, `BackPixels`, `EarthFrame`, shellscreen.cpp:181-282,
   shellmapsel.cpp:1966), the D3D12 upload buffers mapped per texture update, and any upload arena
   (#5). A 64 MB table upload such as the 14:18 one passes through the process heap in one frame.
   Watch `vmem` and add the largest-free-block figure.
4. **Upload spikes on relight.** Relights force a full rebuild (gscreen.cpp:711-714) and, with many
   tints, re-upload colour tables (gputerrain.cpp:1931-1952). Current runs show `relightms` up to
   2.06 ms (20-19-56 line 1350) with few drawers; ion storms and lamp-heavy maps are the case to test.
5. **Atlas fill.** The sprite atlas reached 76 % after ten minutes (20-19-56 line 1491) with no
   reset yet; a reset re-uploads everything in one window. Watch `atlas_fill` and `atlas_resets`
   in long games.
6. **Light pass growth.** Per pixel: up to 64 lights, a 12-step shadow march each
   (fs_worldlight.sc:173), 32 casters per tile (773), and the per-pixel vehicle lighting loop
   (341). GPU time is small now but scales with lamps times covered pixels at 4K.
7. **True 32-bit gaps.** The CPU overlay (`Present texture ... B5G6R5`, log line 37) and all shell
   menus (shelldraw.cpp:1044-1067) are still 565. Closing them costs a little upload bandwidth
   (#17, #10), not frame time.
