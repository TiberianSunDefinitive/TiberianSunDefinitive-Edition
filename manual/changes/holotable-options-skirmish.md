---
title: Options and skirmish setup open on the holotable
category: feature
release: 26.12.14
targets:
- type: key
  id: HoloShell
  effect: changed
---

When the main menu is a holotable, the Options screen and the skirmish setup open on it too. The menu crossfades into either page over 0.4 seconds and back, and the holotable's lattice keeps moving behind the page. The pages keep their layout, controls and grids; their panels and rows are see-through over the lattice, and lists, tips and windows opened over a page (the music playlist, the generator, the prompts) stand on a near-solid fill so the page under them does not show through. The selected or focused item wears the focus mark, drawn the same way as on the menu and the tour: a dark row tinted toward the scheme's accent (GDI green, Nod orange) with an accent bar on its left edge, its label in white and its code, key and small value in the accent; the PLAY button, a call to action, has its accent bar along the bottom. Played as Nod, the pages wear Nod's colours, with highlights in CABAL's orange. Map names, saved setups and seat names too long for their place shrink, then scroll instead of being cut.

Starting a match from the skirmish setup fades the holotable out over the battle's loading, as the tour's deploy does. A screen that follows the holotable (the battle's loading, or the flat menu after `Holotable menu` is turned off on the Options page) shows at once, not an older frame. Options opened during a game, and every other screen, are unchanged. With `Options > Interface > Holotable menu` off, or if the GPU holotable pass cannot load, both pages are drawn flat as before. Only the pages' drawing changes: settings, matches, saves and replays are not affected.
