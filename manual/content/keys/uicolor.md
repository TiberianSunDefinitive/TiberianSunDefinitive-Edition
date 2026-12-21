---
key: UIColor
summary: "ColorScheme name for native credits, tab labels, and radar table headers."
see_also: ["ToolTipColor", "ToolTipBorderColor", "ToolTipBackgroundColor"]
when_omitted:
  kind: value
  value: "<native default>"
---

Set in `[Ingame]` of [UI.INI](/formats/ui-ini/) as the base value, or in a side section such as `[GDI]` or `[Nod]` to override per side. Invalid or missing scheme names fall back from the side override to the `[Ingame]` value and then to the draw site's built-in scheme.
