---
key: WeatherForecast
summary: Drives a billboard animation frame from the map's live atmospheric weather readout.
see_also: [ScreenNoise, NeonFlicker]
when_omitted:
  kind: value
  value: "no"
---

Read on an `AnimType` in `art.ini`. When `yes`, selects the displayed frame from the active atmospheric weather state in the GPU world view rather than stepping linearly through the animation frames.
