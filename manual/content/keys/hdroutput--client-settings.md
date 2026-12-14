---
key: HdrOutput
scope: client-settings
label: "HDR output"
see_also: [HdrPaperWhite, HdrPeakBrightness]
when_omitted:
  kind: value
  value: "0"
---

Read from `[Video]` with the rest of the client settings; it passes through the value the start-up read already took. `0` (Auto) sends HDR10 (10-bit, ST 2084 / BT.2020) on Direct3D 11 and 12 while Windows runs the display in HDR mode and the ordinary 8-bit SDR output otherwise, `1` (On) asks for HDR10 whenever the renderer can give it, and `2` (Off) never sends it. Values outside `0` to `2` are clamped. The whole picture keeps its SDR look and is shown at [paper white](/keys/hdrpaperwhite/#scope-client-settings); only bright battlefield pixels are raised, as [`HdrPeakBrightness`](/keys/hdrpeakbrightness/#scope-client-settings) sets. Vulkan and OpenGL always draw SDR. It changes only what is shown: saves, replays and multiplayer checksums do not carry it. The options row "HDR output" (Video page 2, High Dynamic Range) writes it back to `sun.ini`.
