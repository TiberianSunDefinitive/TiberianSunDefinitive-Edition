---
key: ScreenNoise
summary: Enables render-only video billboard playback and Ion Storm or EMP static interference.
see_also: [NeonFlicker, WeatherForecast]
when_omitted:
  kind: value
  value: "no"
---

Read on an `AnimType` in `art.ini`. Powered billboard loops of at least three frames advance at 0.55 to 0.75 frames per game second, with a short dissolve between frames. Reduce Flashes halves the rate and cuts directly between frames. Ion storms, Ion Cannon strikes and EMP can add static. Ignored when `WeatherForecast=yes` is also set.
