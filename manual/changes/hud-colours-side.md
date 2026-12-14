---
title: HUD colours follow the side by default, house colour as the option
category: feature
release: 26.12.14
targets:
- type: system
  id: sidebar
  effect: changed
- type: key
  id: HudColours
  effect: added
- type: key
  id: HudColour
  effect: removed
---

The HUD colours option is now on the Interface page beside the other HUD settings (the Accessibility page points to
it). Side, the default, draws the HUD in the player's side's scheme, the same values as the holotable menu: GDI in its
amber `#D4A134`; Nod with the red base `#C62828` for blocks, the strong orange `#FF8A2A` for active marks and for the
frames of what is on, selected, ready or hovered, and the line orange `#E8501E` for grids and outlines (the offline
radar face, the end of a transmission, the frames of the taunt menu and the transmission window). House takes the
accent from the player's house colour as before. Green keeps meaning "fine" (ONLINE, power) in both. The change
applies at once in a match and repaints the whole HUD. It is kept in SUN.INI as `[Accessibility] HudColours=Side` or
`House`; the old `HudColour` key is no longer read, because older builds wrote it as House whether or not it was chosen.
The Clock readout row is gone from the Interface page: the head now shows every clock at once.

The LOW POWER tile is a brighter red (`#F03030`) so that its black text keeps 4.97:1 contrast in both sides' schemes
and both HUD colour settings (it had fallen to 3.6:1 on the palette's red).
