---
title: Style the selection band in UI.INI
category: feature
release: 26.12.18
targets:
- type: format
  id: ui-ini
  effect: changed
- type: key
  id: BandBoxColor
  effect: added
- type: key
  id: BandBoxDropShadow
  effect: added
- type: key
  id: BandBoxDropShadowColor
  effect: added
- type: key
  id: BandBoxThick
  effect: added
- type: key
  id: BandBoxTintColors
  effect: added
- type: key
  id: BandBoxTintTransparency
  effect: added
---

`UI.INI` `[Ingame]` supports optional `BandBoxColor=`, `BandBoxThick=`, `BandBoxDropShadow=`, `BandBoxDropShadowColor=`, `BandBoxTintTransparency=` and `BandBoxTintColors=` keys to style the drag-selection rectangle without changing which objects a drag selects. When omitted, the selection band keeps palette colour 15 with no fill or shadow.
