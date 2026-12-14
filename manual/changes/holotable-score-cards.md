---
title: The mission debrief and the match score card take the holotable look
category: feature
release: 26.12.15
targets:
- type: key
  id: HoloShell
  effect: changed
---

The campaign's mission debrief and the score card after a skirmish, LAN or online match are drawn in the same style as the main menu and its other pages. They have the same colours, see-through panels, type, top bar and tiles, and the moving lattice behind them. The debrief wears the scheme of the mission's side, and the score card the scheme of the side its header names (yours, or for a spectator the first winner's): GDI's dark slate with amber and green highlights, or Nod's dark red with red and orange highlights and CABAL's mark. Skirmish and multiplayer Nod seats now also show `NOD` and its red badge on the score card instead of inheriting `[Nod] Side=GDI` from `RULES.INI`. Players keep their own colours in the bars, graphs and keys. Names too long for their place shrink, then scroll, instead of being cut with an ellipsis, and the figures that count up as the card opens keep every digit in a cell of the same width, so they do not shift. The layouts, the figures, the graphs, the best scores, buttons and keys are unchanged.

Both cards open after the match, when the main menu has long closed. They build the holotable again for themselves and let it go when they close, so the movie, map, briefing or menu that follows starts as before.

With `Options > Interface > Holotable menu` off, or if the GPU holotable pass cannot load, both cards are drawn flat as before. Only drawing changes: scores, the best scores list, statistics and saves are not affected.
