---
title: Low-power CRT interference, hum, and music hold
category: feature
release: 26.12.5
targets:
  - type: key
    id: LowPowerInterference
    effect: added
  - type: system
    id: power
    effect: changed
  - type: system
    id: audio-options
    effect: changed
---

Restores CRT scanline interference, rolling bands, horizontal static glitch bars, and a synthesized low-frequency hum while base power drain exceeds supply, holding background music until power recovers. Both the visual overlay (scaled down by Reduce flashes) and the hum follow `[Video] LowPowerInterference` (`yes` by default) and the "Low-power interference" toggle in Video options.
