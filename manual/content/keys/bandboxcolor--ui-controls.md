---
key: BandBoxColor
scope: ui-controls
label: UI controls
summary: The RGB border colour of the drag-selection box.
see_also: [BandBoxThick, BandBoxDropShadow, BandBoxTintTransparency]
when_omitted:
  kind: value
  value: "palette colour 15"
---

In [UI.INI](/formats/ui-ini/), sets the selection band border as three comma-separated values from `0` to `255` for red, green and blue. When omitted or invalid, the band keeps palette colour 15. It does not change which objects a drag selects.

```ini title="UI.INI"
[Ingame]
BandBoxColor=0,255,0
```
