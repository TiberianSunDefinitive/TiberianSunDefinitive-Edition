---
title: Add native text label outline and transparency options
category: feature
release: 26.12.18
targets:
- type: format
  id: ui-ini
  effect: changed
- type: key
  id: TextLabelOutline
  effect: added
- type: key
  id: TextLabelBackgroundTransparency
  effect: added
---

`UI.INI` `[Ingame]` accepts optional `TextLabelOutline=` (default `yes`) and `TextLabelBackgroundTransparency=` (`0` to `100`, default `0`) for native message-list labels and the active edit line without changing chat routing, visibility or RmlUi overlays.
