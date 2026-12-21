---
key: BandBoxTintColors
scope: ui-controls
label: UI controls
summary: Dark and light RGB fill colours blended by ambient light inside the selection box.
see_also: [BandBoxTintTransparency, BandBoxColor]
when_omitted:
  kind: value
  value: "(0,0,0),(255,255,255)"
---

In [UI.INI](/formats/ui-ini/), expects two RGB triplets formatted as `(r,g,b),(r,g,b)` with each channel from `0` to `255`. The translucent interior fill blends from the dark colour at ambient `0` to the light colour at ambient `100` when `BandBoxTintTransparency` is above `0`. Malformed entries leave the current values unchanged.

```ini title="UI.INI"
[Ingame]
BandBoxTintTransparency=25
BandBoxTintColors=(0,60,0),(120,255,120)
```
