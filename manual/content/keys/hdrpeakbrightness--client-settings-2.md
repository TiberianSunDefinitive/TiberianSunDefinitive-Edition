---
key: HdrPeakBrightness
scope: client-settings-2
label: "HDR peak brightness at start-up"
see_also: [HdrOutput, HdrPaperWhite]
when_omitted:
  kind: value
  value: "0"
---

This is the earlier of the two reads of the assignment, made before the window and the renderer exist. It takes the same values as [the later read](/keys/hdrpeakbrightness/#scope-client-settings): `0` for the display's reported peak, a level in nits, or `-1` for no highlight expansion, clamped to `-1` to `10000`.
