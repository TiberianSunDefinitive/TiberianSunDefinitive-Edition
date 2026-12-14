---
title: Ignored god-ray benchmark keys are reported in the debug log
category: fix
release: 26.12.13
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The benchmark keys `[Benchmark] GodRays` and `GodRaysGain` have changed nothing since god rays were switched off in 26.12.12. A run that sets either of them now says so in the debug log, so a benchmark that asks for god rays shows why the picture has none.
