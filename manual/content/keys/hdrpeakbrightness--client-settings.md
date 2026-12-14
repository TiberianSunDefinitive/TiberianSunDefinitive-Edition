---
key: HdrPeakBrightness
scope: client-settings
label: "HDR peak brightness"
see_also: [HdrOutput, HdrPaperWhite]
when_omitted:
  kind: value
  value: "0"
---

Read from `[Video]` with the rest of the client settings; it passes through the value the start-up read already took. While [HDR10 output](/keys/hdroutput/#scope-client-settings) is in use, every bright battlefield pixel (sRGB 225 or more: snow, pale concrete, bright glows) is raised smoothly up to this level. `0` takes the peak the display reports (1000 nits when it reports none), a number sets the peak in nits, and `-1` (Off) raises nothing and keeps the SDR look. Values are clamped to `-1` to `10000`. The interface is never raised, and a lightning flash lifts a pixel no more than it was lifted just before the flash. It has no effect on SDR output. The options row "Peak brightness" (Video page 2, High Dynamic Range) writes it back to `sun.ini`.
