---
title: Shroud border fade default, raised cliff edge tracking, minimap bounds, and pause FX dimming
category: fix
release: 26.12.6
targets:
  - type: key
    id: ShroudBorderWidth
    effect: changed
  - type: system
    id: gpu-world-view
    effect: changed
  - type: system
    id: map-visibility
    effect: changed
---

- Changes `[Video] ShroudBorderWidth` default from `0.5` to `0.25` and computes horizontal feather width as `clamp(0.25 + 0.5 * max(w, 0), 0.25, 3.0)` cells so `"Off"` (`0`) still keeps a subtle `0.25`-cell (`~12 px`) edge and the default stays tight (`0.375` cells).
- Tracks lifted ground and tall cliff art across the top `32` half-cell rows (`Top_Art_Line`) so cliff faces on the top rows remain visible while outer margins stay shrouded.
- Fixes minimap plateau and shroud boundary clamping (`Map`/`Radar`/`ShroudProxy`), validates `SHROUD.SHP`/`FOG.SHP` hashes in match checks, softens pause HDR/FX dimming, and tightens GPU lightmap timing and 5x5 post spacing.
