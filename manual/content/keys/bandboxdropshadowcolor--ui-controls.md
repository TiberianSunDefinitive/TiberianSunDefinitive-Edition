---
key: BandBoxDropShadowColor
scope: ui-controls
label: UI controls
summary: The RGB colour of the drag-selection box drop shadow.
see_also: [BandBoxDropShadow, BandBoxColor]
when_omitted:
  kind: value
  value: "0,0,0"
---

In [UI.INI](/formats/ui-ini/), sets the selection band drop shadow as three comma-separated values from `0` to `255` for red, green and blue. A value that is not three numbers keeps the default black shadow. Used when `BandBoxDropShadow=yes`.

```ini title="UI.INI"
[Ingame]
BandBoxDropShadow=yes
BandBoxDropShadowColor=16,16,16
```
