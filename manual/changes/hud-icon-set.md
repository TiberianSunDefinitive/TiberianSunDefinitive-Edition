---
title: Draw every HUD icon from the new filled icon set
category: feature
release: 26.12.14
targets:
- type: system
  id: sidebar
  effect: changed
---

The HUD's icons are now one family of filled shapes with cut-out details, the set chosen in the icon rounds of
December 2026. They replace the thin outline icons of the command bar, the command card, the page turner, the
spectator's eye and the faction marks, and the traced pictures that the sidebar's Repair, Sell, Power and Waypoint
buttons, the Options button and the four build tabs used until now, so the whole HUD shares one hand. Sell is a
dollar sign. Sizes and places of the icons are unchanged.

A cut-out is painted in the colour of the button behind it, so it follows the button's state (idle, active, hovered).
A disabled icon is dimmed as a whole. The drawing data is generated from the set's file by
`tools/hud_icons/make_hud_icons.js` into `code/hudicons.h`, so a later change to one icon is a change of data.
