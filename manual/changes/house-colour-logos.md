---
title: GDI and Nod emblems take the player's house colour
category: feature
release: 26.11.17
targets:
- type: system
  id: sidebar
  effect: changed
---

The GDI eagle and the Nod scorpion in the sidebar head are now drawn in the colour of the player's house, so a blue Nod player has a blue scorpion and a yellow GDI player keeps a gold-like eagle. A spectator who is watching a player sees that player's emblem in that player's colour; a spectator watching nobody sees a neutral grey one. The emblem on the end-of-match banner takes the colour of the house it speaks for. The black emblem on a won banner stays black.

Each coloured pixel keeps its own luminance, so the shape, edges and shading stay as drawn, and only its hue comes from the house. A colour too dark to read on the dark panels is lifted to a minimum brightness. No picture file is changed; the colour is applied when the picture is drawn. Screens before a colour is chosen (main menu, campaign, briefing and debriefing) keep the classic gold and red.

**House-colour logos** on the Interface options page switches this off (`[Accessibility] HouseLogos=no` in `SUN.INI`); it is on by default, and off restores the classic colours exactly. It changes only how the emblem is drawn, never anything the simulation reads.
