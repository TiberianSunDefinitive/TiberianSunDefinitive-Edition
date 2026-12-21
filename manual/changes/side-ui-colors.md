---
title: Add per-side native UI colors in UI.INI
category: feature
release: 26.12.18
targets:
- type: key
  id: UIColor
  effect: added
- type: key
  id: ToolTipColor
  effect: added
- type: key
  id: ToolTipBorderColor
  effect: added
- type: key
  id: ToolTipBackgroundColor
  effect: added
- type: format
  id: ui-ini
  effect: changed
---

`UI.INI` accepts `UIColor`, `ToolTipColor`, `ToolTipBorderColor`, and `ToolTipBackgroundColor` in `[Ingame]` as base values and in per-side override sections for native-drawn credits, tabs, radar table headers, and tooltips. Overrides recompute cleanly from base values with no cross-side carry-over, clear when returning to menus, keep separate tooltip defaults, and release cached scheme pointers before `ColorSchemes` teardown.
