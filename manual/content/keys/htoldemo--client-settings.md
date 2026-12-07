---
key: HtolDemo
scope: client-settings
label: "HTOL demo"
see_also: ["HTOL", "system:developer-mode"]
when_omitted:
  kind: value
  value: "no"
---

```ini title="sun.ini"
[Developer]
HtolDemo=no
```

Saved under `[Developer]` in `sun.ini` and controlled by the **HTOL demo** row on the Developer options page (shown when `[Debug] Developer=yes`). When both Developer mode and `HtolDemo=yes` are enabled under Definitive rules in a skirmish match (`GAME_SKIRMISH`), the rules loader and match-hash builder load `HTOL.INI` for fixed-wing aircraft and airstrips (also armed independently when running the `-HTOL` benchmark test). Defaults to `no`.
