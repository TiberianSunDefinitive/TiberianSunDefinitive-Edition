---
key: ToolTipBackgroundColor
summary: "RGB color of the native tooltip background fill."
see_also: ["UIColor", "ToolTipColor", "ToolTipBorderColor"]
when_omitted:
  kind: value
  value: "5,6,7"
---

Set in `[Ingame]` of [UI.INI](/formats/ui-ini/) as the base value, or in a side section such as `[GDI]` or `[Nod]` to override per side. A pure black result converts to a non-zero pixel (`0x0020`) so the presenter keeps the tooltip masked out of shroud.
