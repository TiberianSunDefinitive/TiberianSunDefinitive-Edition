---
key: EnvGullsLevel
summary: "Trim for zoomed-in daytime coastal seagulls over long shorelines."
when_omitted:
  kind: value
  value: "0.50"
---

Read from `[Ambience]` in `SPATIAL.INI` as `0.0` to `4.0`. Scales `Env_Gulls` over daytime coastal stretches meeting the surf threshold (`EnvSurfCells`) as the camera zooms past `1.1x` toward `2.0x`.
