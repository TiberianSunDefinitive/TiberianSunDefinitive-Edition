# Performance Monitor and Telemetry Logging

OpenTS includes an in-game performance monitor, live graph overlay, and
asynchronous CSV/JSON telemetry logger. All monitoring is presentation-only and
does not affect simulation state, saves, replays, `RECORD.BIN`, or network
packets.

## Controls

| Control | Default | Effect |
| --- | --- | --- |
| `PerfMonitorCycle` | `Shift+F12` | Cycles overlay mode: `Off`, `Compact`, `Graphs`, `Full`. |
| `PerfMonitorLogToggle` | `Ctrl+Shift+F12` | Starts or stops logging to `Debug\PerfLogs\`. |
| Video Options (`PERFORMANCE MONITOR`) | `Off` | Sets mode, corner, opacity, scale, spike threshold, auto-log, live recording toggle, and opens the logs folder. |

Both hotkeys are rebindable and work during matches, menus, replays, and movie
playback.

## Configuration (`[Monitor]` in `SUN.INI`)

| Key | Default | Values |
| --- | --- | --- |
| `Mode` | `0` | `0` Off, `1` Compact, `2` Graphs, `3` Full |
| `Corner` | `1` | `0` Top-Right, `1` Top-Left, `2` Bottom-Left, `3` Bottom-Right |
| `Opacity` | `85` | `50`..`100` percent |
| `Scale` | `100` | `75`, `100`, `125`, `150` percent |
| `AutoLog` | `no` | Automatically starts and finalizes a session log per match |
| `SpikeThresholdMs` | `50` | `0` Off, `25`, `33`, `50`, `100` ms |

Settings live outside `OptionsClass` (`PerfMonOptionsType` in
`code/options.h`), keeping `RECORD.BIN` binary-compatible.

## Display Modes

- **Compact**: single translucent bar showing average FPS, 1% low FPS, frame
  interval, CPU work ms, GPU ms, simulation TPS, bottleneck tag, multiplayer
  RTT/input delay (when active), and a pulsing `LOG` indicator while recording.
- **Graphs**: KPI header, 240-frame multi-series frame-time graph (total frame,
  GPU, CPU main work, render thread) with 120/60/30 FPS reference lines and red
  stutter markers, per-group CPU bars, GPU/draw/VRAM/RAM strip, and network
  latency/input-delay sparkline (or pacing summary offline).
- **Full**: adds a second column with live CPU stage timings (`FrameProf`),
  per-view GPU timings, top active OS threads, `MemStats` VRAM/RAM categories,
  and world entity counts.

The overlay renders on `VIEW_PRESENT` after `VIEW_CLIP_ENCODE` and clean
screenshot readbacks, so recorded video clips and clean screenshots omit it.
HDR10 output renders the card at paper white.

## Metrics and Units

- **FPS and lows**: measured from `Backend_Submit_Present` wall intervals,
  distinct from simulation TPS (`LastFramesPerSecond`). 1% and 0.1% lows are
  frame-time-weighted over the last 600 frames.
- **CPU and threads**: sampled every 250 ms (`GetProcessTimes`,
  `GetSystemTimes`, `GetThreadTimes`); thread list refreshes every 1000 ms via
  `CreateToolhelp32Snapshot` and `GetThreadDescription`. `PROC` reports
  whole-system percentage and equivalent logical cores; thread groups and the
  top-threads table report one-core percentage (100% = one saturated logical
  core). `Driver/Oth` is the non-negative remainder of process CPU not covered
  by named engine groups.
- **GPU view timings**: `BGFX_DEBUG_PROFILER` turns on automatically only when
  mode is `Graphs`/`Full` or logging is active (unless `[Debug] GpuProfiler` or
  a benchmark launch already enabled it).
- **Stage timings**: `FrameProf::Set_Live(true)` accumulates per-iteration stage
  timings without appending to `FrameProf`'s unbounded `Rows`/`Calls` buffers
  or writing `Debug\FRAMEPROF.TXT`.
- **Bottleneck tags**: `NET-STALL`, `VSYNC/CAP`, `GPU`, `CPU-MAIN`, `CPU-REND`,
  or `BALANCED`.

## Session Logging

Active logging spawns a low-priority background thread (`OpenTS PerfLog`) that
swaps sample batches out of memory every 250 ms or 32 frames and writes:

- `Debug\PerfLogs\perf_YYYYMMDD_HHMMSS.csv`: one row per presented frame
  covering frame time, CPU stages, GPU views, PSO counts, draw/triangle counts,
  VRAM/RAM, CPU/thread groups, `RenderJobs`, simulation TPS, network metrics,
  zoom, entity counts, monitor redraw overhead, and bottleneck tag.
- `Debug\PerfLogs\perf_YYYYMMDD_HHMMSS_summary.json`: duration, frame count,
  percentiles (`p50`, `p95`, `p99`, `p99.9`, `max`), frame-time-weighted 1% and
  0.1% lows, jitter, stutter count, bottleneck percentages, average stage times,
  thread CPU averages/peaks, peak VRAM/RAM, network summary, and the 10 worst
  stutter spikes with dominant stage attribution.

Existing `[Debug] Developer=yes` / `[Developer] FrameStats` and `[Benchmark]`
`Debug\FRAMEPROF.TXT` behavior remain unchanged.
