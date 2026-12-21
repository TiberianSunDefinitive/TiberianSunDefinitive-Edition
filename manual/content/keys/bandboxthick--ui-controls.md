---
key: BandBoxThick
scope: ui-controls
label: UI controls
summary: Draws a doubled border around the drag-selection box.
see_also: [BandBoxColor, BandBoxDropShadow]
when_omitted:
  kind: value
  value: "no"
---

In [UI.INI](/formats/ui-ini/), when set to `yes`, the selection band draws a second border inset by one pixel when the box is wider and taller than two pixels. It does not change which objects a drag selects.

```ini title="UI.INI"
[Ingame]
BandBoxThick=yes
```
