---
key: HoverHighlightColor
scope: ui-controls
label: Sidebar hover highlight outline color
summary: RGB color of the outline drawn around usable hovered sidebar cameos and category tabs.
see_also: ["UIColor", "ToolTipColor", "ToolTipBorderColor", "ToolTipBackgroundColor"]
when_omitted:
  kind: value
  value: "255,255,255"
---

Set in `[Ingame]` of [UI.INI](/formats/ui-ini/) as the base color, or in a side section such as `[GDI]` or `[Nod]` to override per side. The outline appears only around usable hovered cameos and inactive category tabs while input is unlocked; darkened items, empty slots, active tabs, and locked input suppress it. When omitted or invalid, the HUD keeps its native white hover frame.

```ini title="ui.ini"
[GDI]
HoverHighlightColor=255,208,32
```
