---
key: AutoLog
summary: Automatically records a performance CSV log and JSON summary for each match.
see_also: [Mode, Corner, Opacity, Scale, SpikeThresholdMs]
when_omitted:
  kind: value
  value: "no"
---

Local `[Monitor]` setting in `SUN.INI`. When enabled, a background thread writes per-frame telemetry to `Debug\PerfLogs\` from match start until match end. Does not affect simulation state, saves, replays, or `RECORD.BIN`.
