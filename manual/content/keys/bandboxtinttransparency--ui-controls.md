---
key: BandBoxTintTransparency
scope: ui-controls
label: UI controls
summary: Opacity of the translucent fill inside the drag-selection box, from 0 to 100.
see_also: [BandBoxTintColors, BandBoxColor]
when_omitted:
  kind: value
  value: "0"
---

In [UI.INI](/formats/ui-ini/), controls the interior fill opacity of the selection band, clamped to `0` through `100`. A value of `0` disables the fill. Values above `0` blend the two colours from `BandBoxTintColors=` using the scenario's current ambient light level without changing selection bounds.

```ini title="UI.INI"
[Ingame]
BandBoxTintTransparency=25
```
