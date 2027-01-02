---
title: In-game performance monitor, graphs, and telemetry logging
category: feature
release: 26.12.21
targets:
- type: system
  id: rendering
  effect: changed
- type: key
  id: AutoLog
  effect: added
- type: key
  id: Corner
  effect: added
- type: key
  id: Mode
  effect: added
- type: key
  id: Opacity
  effect: added
- type: key
  id: Scale
  effect: added
- type: key
  id: SpikeThresholdMs
  effect: added
- type: command
  id: PerfMonitorCycle
  effect: added
- type: command
  id: PerfMonitorLogToggle
  effect: added
---

Adds a native-resolution performance overlay (`Off`, `Compact`, `Graphs`, `Full`) toggled with `Shift+F12` and configured in Video Options under `[Monitor]`. Tracks presented FPS, frame-time-weighted 1% and 0.1% lows, jitter, stutter spikes, bottleneck tags, CPU and per-thread utilization, GPU view timings, draw/PSO counts, VRAM/RAM categories, simulation TPS and stage timings, entity counts, and multiplayer RTT/loss/input delay/stalls. `Ctrl+Shift+F12` (or `AutoLog=yes`) records per-frame CSV logs and summary JSON reports to `Debug\PerfLogs\` on a background thread. Presentation-only; existing `[Developer] FrameStats`, `FRAMEPROF.TXT`, saves, replays, `RECORD.BIN`, and simulation determinism are unchanged.
