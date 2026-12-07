---
title: Add in-process Developer test suite and closed-loop net/ping benchmark
category: feature
release: 26.12.10
targets:
  - type: key
    id: NetBenchProfile
    effect: added
  - type: command
    id: launch:dev-bench
    effect: added
  - type: command
    id: launch:dev-bench-ctest
    effect: added
  - type: command
    id: launch:dev-bench-profile
    effect: added
  - type: system
    id: v2-shell
    effect: changed
---

The Developer options page now includes a **Test & Net Benchmark** group (`[Developer] NetBenchProfile`, `RUN SUITE`, and `VIEW REPORT`) alongside the headless `-DEVBENCH`, `-DEVBENCH=<profile>`, and `-DEVBENCHCTEST` launch options. Running the benchmark executes deterministic subsystem contract checks and the closed-loop multi-peer lockstep network/ping simulation matrix (`CLEAN_LAN`, `METRO_JITTER`, `LOSSY_WAN`, `PING_SPIKE`, `BLACKOUT_AND_CUT`, and `CMD_WRAP_BURST`), displays a scrollable report modal in the shell, and writes `DEVBENCH_REPORT.TXT` to the `Debug` directory.
