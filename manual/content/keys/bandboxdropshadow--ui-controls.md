---
key: BandBoxDropShadow
scope: ui-controls
label: UI controls
summary: Draws a one-pixel offset drop shadow behind the drag-selection border.
see_also: [BandBoxDropShadowColor, BandBoxThick, BandBoxColor]
when_omitted:
  kind: value
  value: "no"
---

In [UI.INI](/formats/ui-ini/), when set to `yes`, the selection band draws a drop shadow offset one pixel right and down behind its border (and behind the inset border when `BandBoxThick=yes`). It does not change which objects a drag selects.

```ini title="UI.INI"
[Ingame]
BandBoxDropShadow=yes
```
