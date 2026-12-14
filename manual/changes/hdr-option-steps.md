---
title: HDR paper white and peak rows step to the next level
category: fix
release: 26.12.15
targets:
- type: key
  id: HdrPaperWhite
  effect: changed
- type: key
  id: HdrPeakBrightness
  effect: changed
---

On Options, Video, page 2, the Paper white and Peak brightness rows now step through their choices in order of brightness, with "Windows" and "Display" placed at the level Windows reports. One step up from "Windows (240 nits)" now goes to 240 nits and the next step to 280; before, it went straight to 80 nits, the dimmest choice, so the whole picture dimmed while the row was stepped. One step from "Display (500 nits)" goes to 400 or 600 nits instead of 400 or Off. The stored values are unchanged.

The HDR output row's tip now says that Off sends SDR, which Windows shows at its own SDR content brightness. With a paper white above that level (for example 280 nits against Windows' 240), white looks dimmer after a switch to Off; with paper white set to Windows the two match.
