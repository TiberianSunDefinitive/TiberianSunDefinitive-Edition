# Game speed vs GPU offload (DX12 plan impact on sim pacing) - 2026-11-11

Question: "What would the impact of DX12/offload to GPU be on retaining gamespeed dynamics/mechanics
of (I'm assuming, please check) being CPU bound? I don't want game speed to slow."

Status: analysis only. No code, data or INI was changed. Companion to `dx12_gpu_plan.md`.

## 0. Short answer

- Is game speed at risk from GPU offload? **No, offloading cannot slow the simulation by itself**: it removes
  CPU time from the tick. The real risks are indirect (blocking calls that the plan could add to the main
  thread, section 4) and they are avoidable.
- The surprise runs the other way: with the user's current config (`SUN.INI GameSpeed=0`) single player has
  **no fixed tick rate**. Sim ticks == rendered frames. Making rendering faster makes the game **run faster**
  (about 100 ticks/s now; the plan's Stage 1+2 projection of 4-8 ms/frame means 125-250 ticks/s). That needs a
  decision and a cap (section 5, R1), otherwise "retaining game speed dynamics" is violated upwards.
- Yes, the game is CPU-bound, but almost entirely on **software rendering**, not on the simulation (section 1).

## 1. Is the game CPU-bound, and on what work?

Config in effect (`C:\Westwood\SUN\SUN.INI`): `GameSpeed=0`, `[Video] VSync=no`, `Renderer=2` (D3D12),
`RenderFPS=0` (= display refresh). The latest logs confirm it (`GameSpeed = 0`, `RenderFPS = 0`,
`Video: renderer is Direct3D 12`, 3840x2160 B5G6R5).

BENCH fields are in units of 16 TSC cycles. I converted with the plan's assumption of a 4.2 GHz TSC
(1M units = 3.81 ms; unverified until Stage 0 adds wall-clock time, but see the cross-check below). The
BENCH line is printed once per 128 frames (`GScreenClass::Render`, gscreen.cpp:538-566). Frame period below is
the wall-clock gap between consecutive BENCH lines divided by 128, so it does not depend on the TSC guess.

| log | gscreen p50 / p90 (ms) | frame period p50 / p90 (ms) | glow p50 | blit p50 | tactical p50 (per call) | objects p50 |
|---|---|---|---|---|---|---|
| 11-11 08:51 (latest, n=110) | 10.5 / 14.3 | 9.9 / 19.5 | 5.7 | 3.2 | 2.2 | 0.34 |
| 10-11 21:38 (n=54) | 8.5 / 9.3 | 8.9 / 26* | 4.8 | 2.5 | 1.9 | 0.15 |
| 10-11 21:30 (n=252) | 9.1 / 9.9 | 9.8 / 10.6 | 4.6 | 2.7 | 2.1 | 0.40 |
| 10-11 21:06 (n=361) | 10.8 / 16.7 | 11.4 / 23.9 | 5.2 | 3.4 | 2.4 | 0.61 |

\* includes autosave / load stalls (max single period 0.35-1.57 s).

Reading:

1. `gscreen` (the whole `GScreenClass::Render`, which `Main_Loop` calls once per tick) is **90-96% of the frame
   period**. Cross-check that is independent of the TSC guess: frame period minus gscreen is only 0.4-0.7 ms at
   p50 (logs 2-4), and that remainder contains input, `Logic.AI()`, `Queue_AI`, `Sync_Delay`, deferred deletes.
2. The simulation is therefore roughly **0.4-0.7 ms per tick (4-7%)** in these scenes. There is no direct
   whole-sim BENCH field: `BENCH_AI` (logic.cpp:400-402) wraps one `obj->AI()` call, so `ai=` in the log is a
   per-object mean (about 0.001 ms) and says nothing about the total. The 0.4-0.7 ms is inferred by
   subtraction; Stage 0 should add a real `BENCH_SIM` around `Logic.AI()` (see R2).
3. Within render: CPU glow/haze pass 4.6-5.7 ms, composite restore+upload+`bgfx::frame()` ("blit") 2.5-3.4 ms,
   tactical 3 calls x ~2 ms. Terrain/shroud/cell are already nearly free (tile cache). The GPU does almost
   nothing today (a texture upload, a scale quad, a present), which is exactly the dx12 plan's section 1.1.
4. Heavy battle/4K frames: gscreen p90 14.3-16.7 ms, max 17-24 ms, frame period p90 19-26 ms (that is 38-51
   ticks/s). The sim is still tiny in those frames; render is what spikes.

Verdict: **CPU-bound, on software rasterisation of the 4K composite (render), not on simulation.** The sim could
run at well over 1000 ticks/s on this CPU if it were not tied to rendering.

## 2. How sim tick rate relates to render rate in this build

### 2.1 Single player / skirmish (`Session.Type == GAME_NORMAL || GAME_SKIRMISH`)

`Main_Loop` (mainloop.cpp:278-590), per call = one sim tick (`Frame++` at :540):

- :387 `FrameTimer = Options.GameSpeed;` the countdown timer counts 60ths of a second (TIMER_SECOND = 60).
  :393 `_TickMs = GameSpeed>0 ? GameSpeed*1000/60 : 0`.
- :395 `RenderInterp::Mark_Tick_Start()`, then :~420-440 `Map.Input` + `Map.Render()` (one **mandatory** render
  inside the tick), :~470 `Logic.AI()`, :~481 `Queue_AI()`, :545 `RenderInterp::Capture(Frame, _TickMs)`,
  :561 `Sync_Delay()`.
- `Sync_Delay` (mainloop.cpp:808-885): for SP, `while (FrameTimer) { ... if (Render_Pace_Due()) Map.Render(); Sleep(1); }`.
  Extra frames inside the wait are paced by `Render_Interval_Ms()` (`[Video] RenderFPS`, 0 = display refresh) and
  are interpolated by `RenderInterp` (renderinterp.cpp: `Capture`, `Alpha`, `Lerp`; sim positions are lerped
  between the last two ticks; render-only, the sim never reads it).

Consequences:

| `GameSpeed` | meaning | sim ticks/s | extra render frames |
|---|---|---|---|
| 0 (user's setting) | `FrameTimer=0`, `_TickMs=0`; `Sync_Delay` loop body never runs | **unpaced: = loop rate = frame rate** (about 90-110/s idle at 4K now; 40-50/s in heavy frames) | none, one render per tick; `RenderInterp::Alpha()` returns 1 |
| 1 | 1/60 s | 60 | up to display refresh, interpolated |
| 2 / 3 / 4... | 2,3,4 /60 s | 30 / 20 (code default, options.cpp:113) / 15 ... | same |

After 0.2.25 (r22-speed): where the camera zoom can be used (`Observer_Zoom_Allowed()`: Definitive with the
"Camera zoom" option on, or a skirmish observer), single player ticks run on a QPC schedule at every speed: the
next tick is due one tick after the last was due. GameSpeed 0 is held to 140 ticks/s (`FASTEST_TICKS_PER_SECOND`
in mainloop.cpp, 7.1 ms); GameSpeed n keeps its stock length of n x 16 ms (`SystemTimerClass` counts 16 ms, so
speed 1 stays 62.5/s). A tick that starts a whole tick late is not drawn first, up to 3 undrawn ticks in a row
(`PACED_TICKS_PER_DRAW` = 4), so a frame slower than a tick no longer slows the game at any speed; more than 250 ms
behind, the schedule restarts instead of catching up. Frames drawn while waiting are interpolated as before. Every
128th tick is drawn, so the BENCH windows still appear. Without the zoom (Classic, CnCNet, zoom option off), in
benchmark runs, replays and network games, every speed is unchanged. 140 is above every 1x Fastest window in the
0.2.24 logs (129.5/s average and 136/s at most in GDI1A); a heavy 1x skirmish ran 53/s and the same skirmish at the
1.5x start view about 117/s. The first 0.2.25 session (GameSpeed 1) already held 62.2/s at 1x and 62.4/s zoomed.

**If a tick takes longer than its slot (GameSpeed >= 1): the game slows (classic TS behaviour).** `FrameTimer`
is re-armed at the top of every `Main_Loop`, there is no accumulator and no catch-up, and the mandatory
`Map.Render` is part of the tick. So `tick time = max(slot, input + render + sim)`. Render frames are not dropped
to protect the sim; the render is in the critical path. The decoupled-looking part (interpolated extra frames)
only uses slack time that is left over.

Concrete implication today: at 60 ticks/s (16.7 ms slot) the 4K p90 frames (14.3 ms render + 0.6 sim) are
borderline and the worst frames (17-24 ms) would slow the game. At 30 ticks/s there is lots of slack.

### 2.2 Multiplayer (lockstep)

- Same loop, but the pacing branch is mainloop.cpp:350-385: `FrameTimer = TIMER_SECOND / Session.DesiredFrameRate`
  and a millisecond `NetFrameTimer` (`_timer.cpp:41`) drives `Sync_Delay`'s network branch (:826-840), which only
  renders extras while `NetFrameTimer > 10`.
- `Queue_AI()` (queue.cpp:493) does the frame sync: sends the command packets `MaxAhead` frames ahead, then
  `Wait_For_Players(0, ...)` (queue.cpp:~914) **blocks the main thread until every peer's packet for the current
  frame has arrived** (and compares CRCs). The slowest peer, or latency larger than `MaxAhead` allows for,
  stalls everyone. That is the "slowest machine sets the speed" half.
- The other half is explicit: every 128 frames each client sends its average process time
  (`Generate_Process_Time_Event`, queue.cpp:~1790-1815 -> `EventClass::PROCESS_TIME`); the host computes
  (`Generate_Real_Timing_Event`, queue.cpp:~1593-1730)

      DesiredFrameRate = min( 1000 / max_over_players(ProcessTime_ms), specified )
      specified = 60 (GameSpeed 0), 45 (GameSpeed 1), 60/GameSpeed otherwise

  and broadcasts it as a TIMING event with `MaxAhead`. So the **slowest machine's per-tick cost caps the game
  speed for all players**, and MP at GameSpeed 0 is capped at 60 ticks/s while SP at GameSpeed 0 is uncapped
  (about 100). The same unit therefore moves roughly 1.7x faster in the user's SP than in MP. (Also `case 1 -> 45`
  in MP vs 60 ticks/s in SP for the same setting: an inconsistency worth fixing, R1.)
- **Important coupling:** `ProcessTimer` is taken at the top of `Main_Loop` (:319) and `ProcessTicks` is
  accumulated after `Logic.AI()` (:463). `Map.Input()` and the mandatory `Map.Render()` sit between them, so
  **render time (including `bgfx::frame()`/present) is counted in the ProcessTime that sets the lockstep speed.**
  The average is an integer of whole milliseconds, and `1000 / ProcessTime` is integer division.

## 3. What GPU offload changes

Per the dx12 plan: Stage 1 (glow/haze to GPU) -5 to -8 ms, Stage 2 (dirty-rect composite) -2.5 to -4 ms, giving
4-8 ms/frame; Stage 5 (the flip) leaves CPU render below 2 ms. All of it comes out of the mandatory in-tick
render, so tick cost falls from about 10 ms to a few ms.

| situation | effect |
|---|---|
| SP `GameSpeed >= 1` | The slot is met with more slack. 60 ticks/s becomes safe even in 4K battles. More slack for interpolated frames. **Speed can only stay the same.** |
| SP `GameSpeed = 0` (user) | **Game gets faster**: tick rate follows frame rate, projected 125-250/s vs about 100 now. Not a slowdown, but a change of "dynamics" (build times, unit speeds per wall-clock second all scale). dx12 plan 6.7 mentions the tie but only as a benchmark caveat. |
| MP | ProcessTime falls, so the cap `min(1000/ProcessTime, 60)` reaches the 60 ceiling more easily; speed is bounded by the 60 setting and the slowest peer. Strictly improves or equals. |

Offload by itself is therefore safe. The danger is **what else gets onto the main thread** with the GPU path.

## 4. Risks in the planned stages, and the guards

Context for all of them: bgfx runs single-threaded (`bgfx::renderFrame()` before `init`,
bgfxbackend.cpp:673-674), so `bgfx::frame()` executes the D3D12 backend inline on the game thread, inside
`Blit_Display` (gscreen.cpp:605-616), inside `Map.Render`, inside the timed tick, and inside ProcessTime.

| # | risk | where in plan / code | why it threatens speed | guard |
|---|---|---|---|---|
| 1 | Present / vsync wait | `Options.VSync` (SUN.INI `VSync=no` now), `BGFX_RESET_VSYNC` (bgfxbackend.cpp:678, 894) | With vsync on, `bgfx::frame()` blocks up to one refresh interval **per render call**. SP GameSpeed 0 becomes refresh-locked; paced mode: an extra frame started near the tick end can overshoot the slot by up to one refresh (the check `if (!FrameTimer) break` happens only after the render returns); MP: blocking is counted in ProcessTime, capping all peers (60 Hz gives ProcessTime 16 -> 62 ticks/s, 144 Hz gives about 6 -> 166) | Keep vsync off by default (it is). If on: render extra frames only when `remaining_slot > last_frame_cost + margin`; never block on present for the **mandatory** in-tick render (use tearing/`ALLOW_TEARING` present or a waitable swap chain and present from slack time) |
| 2 | Driver queueing / CPU running ahead | bgfx D3D12 frame fences (verify in this revision) | If GPU time per frame exceeds CPU time the CPU waits on a fence inside `frame()` when too many frames are in flight; shows up as render time, exactly as above. On a 4090 with the planned passes GPU time is small (plan: far under 0.5 ms for glows; Stage 5 estimate a few ms at 4K), so not a risk until Stage 5, but unmeasured | Stage 0 `BENCH_PRESENT_SUBMIT` and the `gpu=` field already planned; add a `present_wait` split (time inside `bgfx::frame()`), log p99, and fail the stage if p99 > 1 ms. Cap frames in flight at 2 |
| 3 | GPU read-back stalls | Plan section 5 compare harness (`bgfx::blit` + `readTexture`) | `readTexture` result is only valid frames later; any code that waits for it (or stalls the queue to flush) puts a GPU round trip into the tick | Debug-only, never in normal play, never in a paced benchmark; async with N-frame delay; assert at startup that the compare trigger is off in release configs. No read-back feeding the sim (plan 6.1 already) |
| 4 | GPU profiling flag always on | Stage 0 step 7 `bgfx::setDebug(BGFX_DEBUG_PROFILER)` | Timestamp queries plus resolve each frame can add sync and cost | Enable only for BENCH runs (`Spawner_Benchmark_Frames() > 0`) or a debug INI key |
| 5 | Shader / pipeline-state compile hitches | New programs per stage (`vs_glow`, tiles, sprites, shader permutations for flags) | D3D12 builds PSOs lazily at first draw with a given state/RT-format combination; 20-200 ms stalls on the game thread mid-tick (one slow tick in SP; in MP a spike in the 128-frame average and a `Wait_For_Players` wait on the other side) | Ship precompiled DXIL (plan section 7 already commits generated headers, no runtime shaderc). Add `GpuPrewarm()` at scenario load (frame 0 wait already exists in `Queue_AI`, queue.cpp:~740-800): draw one dummy instance per program x blend x target combination into an offscreen RT. Keep the permutation count bounded; log any frame whose `Map.Render` exceeds 3x median (hitch counter) |
| 6 | Resource creation/streaming during play | Atlas growth, LUT rebuild on relight/ion storm (plan 3.3), voxel pages | `updateTexture2D` into a full upload heap, or atlas rebuild, blocks | Build atlases at load; budget per-tick uploads (for example 4 MB); relight LUT updates are small, but test the ion-storm scenario D under tick-time logging |
| 7 | Stage 2 partial upload | `Backend_Update_Rect` with `makeRef` of the composite | In single-thread mode bgfx copies at `frame()` so safe; becomes a hazard only if bgfx is ever moved to a render thread (the plan says it won't) | Document the single-thread assumption next to `Backend_Update_Rect`; if a render thread is ever introduced, double-buffer the composite |
| 8 | Render side effects now relied on by the sim | `CellClass::ShadowFrame/FogFrame` written by `Draw_Shroud_And_Fog` and serialised (plan 6.2) | Any scheme that skips or defers rendering to protect tick time (R4) must still run these, or saves/sync CRCs diverge | Keep them in a render-independent update, or never skip the draw walk |
| 9 | Determinism / checksum mode | `Spawner_Frame_Checksum()` forces the CPU path (plan stage rules) | Checksum logs cannot validate the GPU path | Dual run: same save with GPU path (sync CRC lines from `Queue_AI`, DebugString of GameCRC) and CPU path; compare `Frame/GameCRC` pairs. Plan section 6.8 already lists tests/syncrec and tests/desync |
| 10 | Wall-clock leaks into sim | `RenderInterp`, `Render_Pace_Due`, `timeGetTime` in `Draw_Action_Line_Segment` | Fine today (render-only). Must stay so for new GPU code | Plan 6.5 rule stands; add a grep check in review: no `QueryPerformanceCounter`/`timeGetTime` in sim code paths |

## 5. Recommended guard rails and plan changes

**R1. Make sim tick rate an explicit, render-independent setting (do this before Stage 1 ships).**
Add a millisecond-based fixed step for SP/skirmish (reuse the `MillisecondSystemTimerClass` already behind
`NetFrameTimer`), selected by a new INI key, for example `[Options] SimHz=` with `0` = today's behaviour
(`GameSpeed` slots). Decision for the user: GameSpeed 0 today is about 100 ticks/s idle and about 40-50 in battle,
i.e. both too fast (vs MP 60) and variable. A fixed 60 matches MP and Firestorm balance; a fixed 100 preserves
today's idle feel. Whatever is chosen, it has to be a cap that GPU speed-ups cannot exceed, and the same cap
should apply in MP (`queue.cpp` specified_frame_rate: unify GameSpeed 1 = 45 vs 60, and let `SimHz` feed
`specified`). Per the project preference, the new default is on, not opt-in; the user picks the number.
Interaction with the plan: its Stage 1+2 projection ("CPU-bound near 120-250 FPS") then means "render has 2-4x
headroom", not "the game runs 2x faster".

**R2. Instrument tick cost, not just render cost (extend Stage 0).** Add `BENCH_SIM` around `Logic.AI()` +
`Queue_AI()`, `BENCH_RENDER_MANDATORY` around the in-tick `Map.Render`, wall-clock tick period (mean, p1/p99),
`overruns` = ticks where `FrameTimer` was already 0 on entry to `Sync_Delay`, `present_wait`, and
`Wait_For_Players` stall total. Print them in the BENCH line (append, do not reorder).

**R3. Acceptance gate per stage in tick terms.** Run the paced benchmark at the chosen rate (and at
`GameSpeed=1`/60 ticks/s) on scenarios A, C, D from the plan: `overruns == 0`, tick p99 <= 1.1x slot, hitch
counter 0 after warm-up. Today's baseline for comparison is the table in section 1; ask the user before each
benchmark batch (project preference).

**R4. Sim must never wait for render (frame-drop path).** Once Stage 5 lands (or earlier if overruns appear):
in `Main_Loop`, if the previous `Sync_Delay` found the tick already late, **skip the mandatory `Map.Render`**
for up to N consecutive ticks (for example draw at least every 4th), and never start an extra frame unless the
slack covers the measured frame cost. Then render drops frames while the sim holds its pace; the game only
slows if sim + input alone exceed the slot (currently 0.4-0.7 ms of 16.7). Prerequisites: the render-side
effects in risk 8 must run regardless (shroud/fog frame writes), `SelectableObjects` registration is
local-only but picking between ticks must tolerate a stale list, and verify with the determinism audit
(`determinism_netcode_save_audit.md`) that no saved or CRC-covered state is written by `Draw_It` paths.

**R5. Keep presentation non-blocking.** vsync off by default stays; tearing-allowed present; maximum 2 frames in
flight; presents of extra (slack) frames only. If the user later turns vsync on, only slack frames wait on it.

**R6. Pre-warm all GPU pipelines at scenario load, forbid runtime shader compilation, budget uploads.**
(risks 5, 6). Treat any single `Map.Render` over 3x the median as a bug to log.

**R7. Multiplayer.** Keep the ProcessTime measurement as is (it is honest: a machine whose render is slow *should*
slow the lockstep). Do not exclude render from it. Verify instead that after offload `ProcessTime` stays at 0-3 ms
so the 60 cap, not render, sets the speed; test a mixed pair (one client on CPU fallback path, one on GPU path):
the game must run at the slower client's speed without desync. Fallback-to-CPU (shader/device failure, plan stage
rules) must not be silently different in pacing; log it.

**R8. Edits to `dx12_gpu_plan.md`:** (a) section 1.3/10: replace "CPU-bound near 120-250 FPS" with the tick-rate
caveat above; (b) section 6 rule 7: change from a benchmarking tip to a product rule referencing R1; (c) Stage 0
task list: add R2 fields and the profiler-flag restriction (risk 4); (d) every stage's acceptance: add R3 tick
gate; (e) Stage 0/1: add `GpuPrewarm` (R6); (f) add a stage "0.5 pacing" implementing R1 and, later, R4.

## 6. Files and functions referenced

- mainloop.cpp: `Main_Loop` (278), pacing setup (350-395), `Render_Pace_Due`, `Render_Interval_Ms`, `Sync_Delay` (808).
- renderinterp.cpp: `RenderInterp::Mark_Tick_Start`, `Capture`, `Alpha` (returns 1 when `_TickMs <= 0`).
- queue.cpp: `Queue_AI` (493), `Wait_For_Players` (1183), `Generate_Real_Timing_Event` (1593), `Generate_Process_Time_Event` (~1780).
- options.cpp:113 (`GameSpeed(3)` default), options.h `RenderFPS`, `VSync`; event.cpp:1194 (GAMESPEED event keeps all
  clients in step); netshare.cpp (lobby GameSpeed sync).
- gscreen.cpp: `GScreenClass::Render` (484-566) BENCH line; logic.cpp:400 `BENCH_AI` (per object); bench.cpp `Benchmark::Value`.
- bgfxbackend.cpp: `Backend_Init` (665), `Backend_Set_VSync` (888), `bgfx::frame()` (~1132), `bgfx::renderFrame()` (674).
- Logs read: `Debug\DEBUG_11-11-2026_08-51-40.LOG`, `DEBUG_10-11-2026_21-38-27.LOG`, `21-30-00`, `21-06-41`.

## 7. Caveats

- TSC frequency assumed 4.2 GHz as in the plan; the frame-period column and the "gscreen is 90-96% of the frame"
  conclusion hold without it (the remainder 0.4-0.7 ms is computed from wall-clock gaps vs `gscreen`; if the TSC
  were off by 20% the gscreen share would change by a few points only).
- bgfx D3D12 in-flight frame limits and PSO creation timing were not read in the bgfx source here; marked "verify".
- The multiplayer path was read, not run. Whether `Draw_It` writes anything that the sync CRC covers (R4) is not
  checked beyond the plan's own note about `ShadowFrame/FogFrame`.
