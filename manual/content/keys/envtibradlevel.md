---
key: EnvTibRadLevel
summary: "Trim for the zoomed-in Geiger and crystal radiation layer over Tiberium fields."
when_omitted:
  kind: value
  value: "0.85"
---

Read from `[Ambience]` in `SPATIAL.INI` as `0.0` to `4.0`. Scales `Env_TibRad` over green and blue Tiberium fields as the camera zooms past `1.1x` toward `2.0x`.
