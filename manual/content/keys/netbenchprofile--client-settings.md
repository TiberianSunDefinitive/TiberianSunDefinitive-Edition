---
key: NetBenchProfile
scope: client-settings
label: "Net profile"
see_also: ["system:developer-mode", "system:v2-shell"]
when_omitted:
  kind: value
  value: "0"
---

```ini title="sun.ini"
[Developer]
NetBenchProfile=0
```

Saved under `[Developer]` in `sun.ini` and controlled by the **Net profile** row in the Test & Net Benchmark group on the Developer options page (shown when `[Debug] Developer=yes`). Selects which closed-loop network/ping simulation preset `RUN SUITE` exercises (`0` Full Matrix, `1` `CLEAN_LAN`, `2` `METRO_JITTER`, `3` `LOSSY_WAN`, `4` `PING_SPIKE`, `5` `BLACKOUT_AND_CUT`, `6` `CMD_WRAP_BURST`). Only saved while `[Debug] Developer=yes` is enabled; defaults to `0`.
