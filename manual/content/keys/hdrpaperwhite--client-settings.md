---
key: HdrPaperWhite
scope: client-settings
label: "HDR paper white"
see_also: [HdrOutput, HdrPeakBrightness]
when_omitted:
  kind: value
  value: "0"
---

Read from `[Video]` with the rest of the client settings; it passes through the value the start-up read already took. While [HDR10 output](/keys/hdroutput/#scope-client-settings) is in use, this is how bright the SDR white of the picture is shown, in nits. `0` takes the SDR content brightness Windows reports for the display (200 nits when Windows reports none); the options row offers `80` to `400`. Values are clamped to `0` to `1000`. It has no effect on SDR output. The options row "Paper white" (Video page 2, High Dynamic Range) writes it back to `sun.ini`.
