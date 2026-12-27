---
key: PipWrap
scope: aircrafttype
label: "Ammo pip wrap threshold"
see_also: ["PipScale", "Ammo"]
when_omitted:
  kind: value
  value: "0"
---

```ini title="rules.ini"
[ORCA]
PipScale=Ammo
Ammo=10
PipWrap=5
```

For `PipScale=Ammo` object types, wraps ammunition pips into columns/tiers of `PipWrap` rounds each. The value is held between `0` and `100`. When `PipWrap` is `0`, pips draw up to `Max_Pips()` on a single ammo frame (`PIP2_AMMO`). When positive, up to `PipWrap` pips draw and higher ammunition counts cycle through successive frames in `pips2.shp` (or `UNITIND_PIP_AMMO + level`) computed from `(ammo - 1 - index) / PipWrap`.
