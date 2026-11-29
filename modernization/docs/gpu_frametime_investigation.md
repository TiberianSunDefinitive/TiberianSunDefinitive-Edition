# GPU frame time investigation (2026-11-14, read-only)

Nothing was edited, built or run. Evidence: code in `C:\Westwood\SUN\OpenTS-src\code`, bgfx in `thirdparty\bgfx.cmake\bgfx\src`, logs in `C:\Westwood\SUN\Debug`, section 12 of `dx12_gpu_plan.md`.
Units: BENCH fields are TSC/16 ticks, about 262,500 per ms (4.2 GHz TSC assumed, as in the plan). "Proved" = the code or a log says so; "guess" = inference.

## Summary

1. The "2-3 ms unexplained in gscreen" is mostly an accounting error. `BENCH tactical` is the mean per call, and `Tactical::Render` is called three times a frame (pan, background, foreground), so the per-frame tactical cost is 3 x the logged value. With that, the gap falls from about 2.1 ms to about 0.7 ms (normal play) and from about 8 ms to about 0.5 ms (GPU view). The remaining 0.5-1 ms is real and unmeasured; ranked candidates and the extra timers that would settle it are in section 1.
2. bgfx D3D12 `TextureD3D12::update` (renderer_d3d12.cpp line 6452) calls `createCommittedResource(... Upload ...)` for every update, then maps, copies, and releases it after the frame fence. A per-frame-in-flight upload arena would remove that. It is a contained change (about 60 lines) in third-party code, with moderate risk. Normal play makes about 5-9 updates per present; the GPU view about 2-5 steady, many more while the atlas fills.
3. Yes, one session after the fix exists: `DEBUG_14-11-2026_20-18-04.LOG` (view off, Pentagram skirmish, 20:19:22-20:22:00). It does not show 2-3 ms frames: framems averages 9.6 ms. But gscreen minus blit (the CPU composite side) is 2.9 ms, back near the old level, and the rest is the present, which is GPU-bound (gpu 6.6 ms against 1.0 ms in the last clean session) while a GPU training job was running on the same RTX 4090. So it is not a clean measurement either way.

## 1. Unexplained time in gscreen

### What is measured (code)
`GScreenClass::Render` (gscreen.cpp 506-608) brackets everything with `BENCH_GSCREEN_RENDER` (one sample per frame). Inside it:

| Logged field | Where | Samples |
|---|---|---|
| `tactical` | `Tactical::Render` Begin at tactical.cpp 2622, End at 2787 (pan pass early return) and 4538 | 3 per frame (gscreen.cpp 554, 555, 557) |
| `objects`, `glow`, `weather`, `shroud`, `cell`, `combatfx` | nested inside the tactical foreground pass | per call, some zero on non-foreground frames |
| `blit` | `Blit_Display` (gscreen.cpp 765-776) | 1 per frame, includes frames that skip the present |
| `upload`, `submit` | video.cpp 1170-1190 | 1 per present only, not per frame |

`Benchmark::Value()` (bench.cpp) is the mean over the last up to 256 events. So `tactical` is (pan + background + foreground)/3 and a 256-event window spans about 85 frames, while `gscreen` spans 256 frames. `upload` and `submit` are per present, so they cannot be added to `blit` without the present fraction.

### Numbers (per frame, ms)
Rows = BENCH windows, `gscreen - 3*tactical - blit`:

| Session | n | gscreen | 3 x tactical | blit | gap using 1 x tactical | gap using 3 x tactical |
|---|---|---|---|---|---|---|
| `DEBUG_14-11-2026_20-18-04.LOG`, 20:19:22-20:22:00, view off | 126 | 8.68 | 2.18 | 5.81 | 2.14 | 0.68 (range -0.15 to 1.21) |
| same, first half / second half | 66 / 60 | 7.12 / 10.39 | 1.86 / 2.54 | 4.59 / 7.15 | 1.91 / 2.40 | 0.66 / 0.70 |
| `DEBUG_14-11-2026_18-34-33.LOG`, view off, before the fix | 4 | 3.86 | 1.64 | 1.27 | 2.04 | 0.96 |
| `DEBUG_14-11-2026_20-40-54.LOG`, after 20:42, GPU view on | 35 | 20.46 | 11.19 | 8.76 | 7.97 | 0.51 |

The old "2-3 ms" matches the 1 x tactical column (2.0-2.4 ms), which is the single-sample error. The GPU-view row is the strongest check: a plain 1 x subtraction leaves 8 ms, 3 x leaves 0.5 ms. **Proved** by code (three calls) plus the arithmetic above. Residual noise from the window mismatch is about 0.3 ms (values below zero occur).

### What runs in the real 0.5-1 ms (code between the timers)
In gscreen.cpp order, outside `tactical` and `blit`:
1. `Observer_Zoom_Apply`, `GpuSprite_Begin_Frame`, `GpuTerrain_Want_Compare`, the world-view bookkeeping, `CompositeDirty_Reset` on a complete redraw (gscreen.cpp 508-545).
2. `Draw_It(complete)` (gscreen.cpp 556): the radar (`RadarClass::Draw_It` runs `Process_Radar_Events`, `Beacon_Radar_Process`, `Render_Radar` every frame; `Render_Radar` redraws the background plus blits on any radar event, scroll or pixel), sidebar (cameo strips; or `Hud_Draw` when `Hud_Active()`), power bar, tabs, credits. `BENCH_SIDEBAR`, `BENCH_POWER`, `BENCH_TABS` already exist and are started (sidebar.cpp 1368/1390, power.cpp 371, credits.cpp 110) but are never printed. `BENCH_RADAR` exists but is never started.
3. The interface scope (gscreen.cpp 561-602): `BattleOverlay_Draw_Threats`, one `Video_Ui_Scope_Rect` per gadget, `Buttons->Draw_All`, `Session.Messages.Draw`, tooltip. `Video_Ui_Scope_Rect` copies the "before" tile on first touch (32 x 32 tiles, video.cpp 504/657) and `Video_Ui_Scope_Close` (video.cpp 680-725) compares every used tile pixel by pixel, every frame.
4. The timer calls themselves (negligible).

Not in the residual: `Heal_Dialog_Controls`, `Update_Overlay_Exclusions` (EnumThreadWindows), `Video_Mark_Dirty`, `Ui_Send_Mask` and the present itself are inside `blit` or `upload`.

### Ranking (guess, code-based)
1. Counting artefact (about 1.5 ms of the 2.1 ms; proved).
2. Interface scope close/compare plus tile copies (video.cpp 680-725): a few dozen to a few hundred tiles x 1024 pixels per frame. The 2048-slot gadget case was removed, but sidebar gadgets still mark tiles. Estimated 0.1-0.4 ms.
3. `RadarClass::Draw_It` / `Render_Radar` (event-driven redraws plus per-frame event processing): 0.1-0.3 ms.
4. Sidebar/power/tab/credit `Draw_It` and `Hud_Draw` (HUD work is under way; the 20:18 exe may not include it): 0.05-0.3 ms.
5. Frame set-up (`GpuSprite_Begin_Frame`, `CompositeDirty_Reset`, zoom): under 0.1 ms.
No log distinguishes these.

### Timing fields that would settle it (not added)
Name / place:
- `tac_pan`, `tac_bg`, `tac_fg`: three new benches (or accumulate a per-frame sum) at the Begin/End of `Tactical::Render`, chosen by `drawpass`. Removes the per-call ambiguity. Or log `tactical_frame` = sum per frame.
- `gs_pre`: gscreen.cpp from line 508 (before `Observer_Zoom_Apply`) to just before `TacticalMap->Render(... PAN)`.
- `gs_drawit`: around `Draw_It(complete)` at gscreen.cpp 556. Inside it, print the existing `sidebar`, `power`, `tabs`; start `BENCH_RADAR` around `RadarClass::Draw_It`; add `hud` around `Hud_Draw` (hud.cpp 4636).
- `ui_draw`: gscreen.cpp from `Video_Ui_Screen_Layer(true)` to just before `Video_Ui_Scope_Close()`; `ui_close`: inside `Video_Ui_Scope_Close` (video.cpp 680-725); also log `_UiUsed` (tiles in use) once per window.
- `blit_pre`: `Can_Present_Playfield` through `Heal_Dialog_Controls` in `Blit_Display`; `presents`: `Benches[BENCH_PRESENT_SUBMIT].Count()` difference per window (already counted, just not printed), so `upload` and `submit` can be turned into per-frame figures.
- Inside `Backend_Submit_Present` (bgfxbackend.cpp): `frame_call` around `bgfx::frame()` (the update consumption and any wait for the GPU) separate from the set-up before it. This would show whether `submit` is CPU work or waiting.
- A matching sample window for all fields (reset all at the same frame), so means are comparable.

## 2. bgfx D3D12 texture update cost

### Cause (proved by source)
`TextureD3D12::update` (renderer_d3d12.cpp 6356-6480) does, per call: `setState(COPY_DEST)` (a resource barrier on the whole texture), `GetCopyableFootprints`, then at line 6452 `createCommittedResource(device, HeapProperty::Upload, totalBytes)`, `Map`, a row-by-row `bx::memCopy` into it, `Unmap`, `CopyTextureRegion`, `setState(back)` (second barrier), and `m_cmd.release(staging)` (line 6475). The release only queues the resource on `m_release[m_control.m_current]`; it is destroyed when that command list's fence completes (`CommandQueueD3D12::consume`, 4783-4800). So every update creates and later destroys a committed upload heap resource. Committed resource creation goes through the OS video memory manager (allocation, page-aligned, zeroed) and is the likely main fixed cost. The ~0.2 ms CPU and ~0.07 ms GPU per update come from fits of earlier logs (plan section 12); the code explains the mechanism but the 0.2 ms itself is a fit, not a direct measurement.

Side effect that matters: even a full-width band that the game passes as a `makeRef` (bgfxbackend.cpp 2255-2270, "reference the caller's pixels") is copied once by `memCopy` into the new upload buffer. So the "no copy" optimisation does not remove the 15 MB copy on D3D12; it only removes bgfx's own `copy`. Large bands therefore cost bytes (write-combined memory) as well as allocation: 5.9 MB on average per present in the 20:18 session (`cupload_kb`, max 13.3 MB).

### Possible fix
In `TextureD3D12::update` (and the same pattern at 5474 for buffers and 6223 for creation), replace the per-call committed resource with a sub-allocation from a persistent, persistently-mapped upload arena:
- One arena (for example 32-64 MB, created lazily, upload heap, mapped once) per command-list slot, reset when `consume()` frees that slot (the same moment `m_release` is drained, so the GPU has finished reading). Allocation: align offset to 512 bytes (`D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT`), row pitch already 256-aligned from `GetCopyableFootprints`; set `layout.Offset` to the arena offset and use the arena resource as `src`.
- If the request does not fit, fall back to the current path.
- Optionally also batch the two barriers per texture per frame (second saving; riskier).
Expected gain: removes the allocation cost per update (about 0.2 ms CPU each as fitted; 5-9 updates per present in normal play means about 1-1.8 ms per present; less in the GPU view). Does not remove the byte copy. Not measurable here without building.

Risks: (a) third-party code in a bgfx.cmake submodule (commit `1d81176db`), so the change must be kept as a patch applied at configure time; (b) lifetime bugs (arena reuse before the GPU finished) give flicker or corrupt textures, nothing worse, and the slot-fence tie above is the same rule bgfx already uses; (c) memory: a persistent 32-64 MB host-visible heap per in-flight slot (kMaxCommandLists is 256 but only the few used slots would allocate; cap the pool); (d) device-loss/reset paths must free the arenas; (e) bgfx single-thread mode here (inline consume), so no threading risk found. Safe-ish and contained, but it needs the D3D12 debug layer run once. Alternatives with no third-party change: merge updates further in the game (already done for the frame texture and UI mask), replace per-frame data-texture updates with transient buffers (they cost no update; `_Data` in gpusprite.cpp 2749 and `_DataTex` in gpulight.cpp 437 are per-frame updates).

### Updates per frame now
Call sites of `bgfx::updateTexture2D` (grep): bgfxbackend.cpp 1001 (shroud mask), 1546 (UI mask), 1628 (zoom screen UI), 2269/2278/2288 (frame texture rects); gpusprite.cpp 912 (atlas), 1053 (colour LUT), 1226 (light table), 1273-1274 (true-colour atlas + aux), 1315/1331 (bands), 1558 (voxel page), 2749 (data texture, once per frame when anything drawn); gputerrain.cpp 585, 637 (remap/smooth tables), 764/777 (palette LUTs), 869 and 912 (tile atlas and light atlas, on first use of a shape); gpulight.cpp 437 (light data, when dirty).

Normal play (view off): per present, the frame texture takes the composite grid rects (merged to at most 6, plus sidebar) = `cupload_rects` 3-7, mean about 5 in `DEBUG_14-11-2026_20-18-04.LOG`; the UI mask 1-2 (comment at bgfxbackend.cpp 1442); the shroud mask 0-1 (when the soft shroud changes). Total about 5-9 updates per present, about 0.4-0.6 of frames present. At 0.2 ms each that is 1-1.8 ms per present. (`cupload_rects` is the average per present.)
GPU view on (`DEBUG_14-11-2026_20-40-54.LOG`, `[GPUSPRITE_STATS]`): atlas uploads per 256-frame window 675 and 673 (about 2.6 per frame) while the atlas filled (20:41:29 and 20:41:35), 25 at 20:42:21, 5 at 20:43:26 (under 0.1 per frame). Steady state per frame: sprite data texture 1, light data 0-1 (only when lights change), frame texture `cupload_rects` 1-3 per present, UI mask 0-1, shroud 0-1, plus rare LUT/band/voxel page updates. About 3-6 per frame steady, and 5-10 per frame in the first minute after a map load. During the fill the GPU view paid up to about 2.6 updates per frame in atlas alone (about 0.5 ms).

## 3. Normal-play regression check

Which build the sessions ran is inferred, not logged. Evidence for "after the fix": source times `compositedirty.cpp` 14:58, `video.cpp` 14:55, `gscreen.cpp` 19:42:23 (the gadget skip is in the file); `Game.locked.*.pdb` in `build\bin\Release` show builds at 19:43:04, 19:45:32 and 20:25:11 (later ones 20:25-20:53), so the 20:18 exe was built after the gscreen edit. Section 12 states the fixes were never run. The merged rects are visible in the log (`cupload_rects` 3-7 against 11-40 before), which supports it. The gadget skip is not visible: `upload` is 1.1-1.5 ms (predicted 0.1-0.3), but much of that is probably the frame-rect copy (5.9 MB per present, see section 2), so this is not evidence either way.

Sessions after the fix (all in `C:\Westwood\SUN\Debug`):
- `DEBUG_14-11-2026_20-18-04.LOG` (Pentagram skirmish, view off, GpuWorld=0/0, 20:19:22-20:22:00 steady part; 126 windows; Average FPS = 96 per the closing line, over the whole run including loading). Averages: framems 9.6 ms (range 5.4-20), p99 33 ms (windows up to 194), gscreen 8.7 ms (first half 7.1, second half 10.4), blit 5.8 ms, upload 1.5 ms per present, submit 11.8 ms per present, gpu 6.6 ms, cupload 5 rects / 5.9 MB per present, cfull almost always 0 (spikes of 5-61 at times of scrolling, listed as `tactical_full` in `cfull_cause`). Compare 18:34 (before the fix, view off): framems 4.0, gscreen 3.9, blit 1.3, gpu 1.0 (4 windows only).
- `DEBUG_14-11-2026_20-24-11.LOG`: 3 windows, mostly shell/menu (present spikes of 600-900 ms) and Average FPS 7; not usable.
- `DEBUG_14-11-2026_20-40-54.LOG`: GPU view on (GpuWorld=1/1), framems 21 ms, not a normal-play check.
- Later logs in the folder have no BENCH lines.

Reading: gscreen minus blit = 2.9 ms (about 3-6 ms less than before the fix if the pre-fix gscreen of 8-18 ms in plan section 12 was mostly composite; the plan gave no split). The whole frame is not back to 2-3 ms because `blit` is 5.8 ms: per-present submit is 11.8 ms and gpu time is 6.6 ms, against 1.0 ms at 18:34. A confound is documented: `Reference\OmniVoice\exp` training logs show the GPU busy with training during this session (eva_full from 20:11:27 to at least 20:45:22; cabal_lora 20:02:51-20:08:49+). `nvidia-smi` reads 1% now, so I could not re-check under load. Guess: that load, not the game, explains most of the 5-6 ms extra GPU time and long submits. **No clean after-fix normal-play measurement exists.** A rerun with the GPU otherwise idle is needed.

## Recommended next changes (gain against risk)
1. Re-measure normal play with nothing else on the GPU, view off, on the same map (no code change; settles question 3). Highest value, zero risk.
2. Print the existing sidebar/power/tab benches, add the per-pass `tac_*` and `presents` fields and the `frame_call` field listed above (small logging-only edits, low risk). Makes the residual and the GPU-wait visible.
3. Use a per-slot upload arena for `TextureD3D12::update` (section 2). Expected 1-1.8 ms per present in normal play. Medium effort, moderate risk (third-party patch; test with the debug layer).
4. Move per-frame data textures (`_Data`, light `_DataTex`) to transient buffers or one update per frame (gpusprite.cpp, gpulight.cpp). Saves about 0.2-0.4 ms per frame in the GPU view; these files are being edited by another agent, so wait.
5. Reduce bytes per present (5.9 MB average): the merge limit trades updates for bytes; with an arena in place the limit could be lowered. Low gain until item 3 exists.
6. Interface-scope compare (`Video_Ui_Scope_Close`): only after the new timer shows it above 0.3 ms.
