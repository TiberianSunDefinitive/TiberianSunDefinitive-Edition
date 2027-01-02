---
key: SpikeThresholdMs
summary: Sets the frame-interval threshold in milliseconds for stutter spike markers.
see_also: [Mode, Corner, Opacity, Scale, AutoLog]
when_omitted:
  kind: value
  value: "50"
---

Local `[Monitor]` setting in `SUN.INI` accepting `0` (Off), `25`, `33`, `50`, or `100` milliseconds. Marks frame intervals above the threshold on the frame-time graph and in session log summaries. Does not affect simulation state, saves, replays, or `RECORD.BIN`.
