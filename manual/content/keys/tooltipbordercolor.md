---
key: ToolTipBorderColor
summary: "RGB color of the native tooltip border."
see_also: ["UIColor", "ToolTipColor", "ToolTipBackgroundColor"]
when_omitted:
  kind: value
  value: "0,255,0"
---

Set in `[Ingame]` of [UI.INI](/formats/ui-ini/) as the base value, or in a side section such as `[GDI]` or `[Nod]` to override per side. Invalid or omitted values keep the base or default border color independently of tooltip text and background colors.
