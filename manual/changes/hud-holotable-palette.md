---
title: Give the HUD the holotable menu's greys and side colours
category: feature
release: 26.12.14
targets:
- type: system
  id: sidebar
  effect: changed
---

The HUD takes the lessons of the new holotable menu without changing its layout. Its panel fills, rules, borders,
greys and whites now use the holotable palette of the player's side: cool green-grey for GDI, warm red-grey for Nod.
The HUD stays opaque over the battlefield. Where it uses a fixed colour rather than the house colour (the side
colours with HUD colour set to Faction, the power states, caution and the storage gauge), GDI's amber is the
holotable's amber `#D4A134`, red is `#C62828`, and the green of "power fine" and "radar online" is the menu's green
`#63D297` for both sides. With HUD colour set to Faction, Nod's active marks (an active button's icon, a flashing tab)
are the Nod scheme's strong orange `#FF8A2A`, and its blocks stay red. Disabled icons and text keep about 3:1 contrast
with the new greys. The hovered Resume button of the transmission window and the hovered Launch button of the
dropship bay are drawn by the same focus mark as the menus, so they follow any change to it. The house colour option
for the HUD is unchanged and stays the default.
