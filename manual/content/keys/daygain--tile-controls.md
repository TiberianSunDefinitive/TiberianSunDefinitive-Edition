---
key: DayGain
scope: tile-controls
summary: Brightness of a theater's own HD art by day.
see_also: [DayContrast]
when_omitted:
  kind: value
  value: "1"
  note: The art keeps its brightness.
---

The colors of a theater's own HD ground, overlays and terrain objects are multiplied by this factor, from `0.5` to `2`, before `DayContrast` is applied. It holds by day and fades out toward night. [Daylight of HD art](/formats/theater-control/#daylight-of-hd-art) says what keeps its colors.
