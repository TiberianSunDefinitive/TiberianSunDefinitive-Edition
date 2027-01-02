---
key: NeonFlicker
summary: Enables render-only neon signage playback and Ion Storm or EMP flicker interference.
see_also: [ScreenNoise, WeatherForecast]
when_omitted:
  kind: value
  value: "no"
---

Read on an `AnimType` in `art.ini`. Powered neon signs hold a steady image in calm conditions unless `ScreenNoise=yes` controls playback. Ion storms, Ion Cannon strikes and EMP can still cause flicker. Ignored when `WeatherForecast=yes` is also set.
