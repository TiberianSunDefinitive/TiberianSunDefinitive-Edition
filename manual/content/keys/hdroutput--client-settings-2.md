---
key: HdrOutput
scope: client-settings-2
label: "HDR output at start-up"
see_also: [HdrPaperWhite, HdrPeakBrightness]
when_omitted:
  kind: value
  value: "0"
---

This is the earlier of the two reads of the assignment, made before the window and the renderer exist, so that the first frame already goes out in the right format. It takes the same values as [the later read](/keys/hdroutput/#scope-client-settings): `0` Auto (follow the display), `1` On, `2` Off, clamped to that range.
