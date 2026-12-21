---
key: TextLabelBackgroundTransparency
summary: "Opacity from 0 to 100 for a translucent background box behind native message-list text labels."
see_also: ["TextLabelOutline"]
when_omitted:
  kind: value
  value: "0"
---

Set in `[Ingame]` of [UI.INI](/formats/ui-ini/). Values are clamped to `0` through `100`. A value of `0` keeps the solid palette-index background color. Positive values draw a translucent rectangle clipped to the text bounds and surface using the palette color from `Options.TextBackgroundColor` (or black when that option is `0`).
