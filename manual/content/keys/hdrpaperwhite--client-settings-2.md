---
key: HdrPaperWhite
scope: client-settings-2
label: "HDR paper white at start-up"
see_also: [HdrOutput, HdrPeakBrightness]
when_omitted:
  kind: value
  value: "0"
---

This is the earlier of the two reads of the assignment, made before the window and the renderer exist. It takes the same values as [the later read](/keys/hdrpaperwhite/#scope-client-settings): `0` for the SDR content brightness Windows reports, or a level in nits, clamped to `0` to `1000`.
