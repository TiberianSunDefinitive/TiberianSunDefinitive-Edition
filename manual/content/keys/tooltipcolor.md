---
key: ToolTipColor
summary: "ColorScheme name for native tooltip text."
see_also: ["UIColor", "ToolTipBorderColor", "ToolTipBackgroundColor"]
when_omitted:
  kind: value
  value: "Green"
---

Set in `[Ingame]` of [UI.INI](/formats/ui-ini/) as the base value, or in a side section such as `[GDI]` or `[Nod]` to override per side. Invalid or missing scheme names fall back to the base value and then `Green`.
