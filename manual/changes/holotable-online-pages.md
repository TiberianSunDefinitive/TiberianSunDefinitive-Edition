---
title: The online lobbies and the menu duel open on the holotable
category: feature
release: 26.12.14
targets:
- type: key
  id: HoloShell
  effect: changed
---

When the main menu is a holotable, the CnCNet lobby, the LAN lobby, their game rooms, the XWIS sign-in and lobby, and the hidden EVA versus CABAL duel open on it too, in the same style as Options and the skirmish setup. The menu crossfades into each page and back. Layouts, controls, key bindings and functions are unchanged. The selected game, map, relay or channel wears the same focus mark as on the menu: a dark row tinted toward the scheme's accent (GDI green, Nod orange) with an accent bar on its left edge, its label in white and its code, key and small value in the accent. Windows opened over a lobby (connection, settings, relays, Discord, hosting and password prompts) stand on a near-solid fill. Game, host, map, player and relay names too long for their place shrink, then scroll instead of being cut, and text typed into a field shrinks, then shows its end, instead of being cut with an ellipsis. The emblem at the top of each page follows the menu: CABAL's when the menu is Nod's.

The backdrop's moving lights (the streaks and the short pulses along the lattice) now stay behind the interface everywhere: on the menu and the tour they no longer cross the globe's viewport, its frame or the globe, and through a see-through panel they show only as faintly as the lattice does.

With `Options > Interface > Holotable menu` off, or if the GPU holotable pass cannot load, the pages are drawn flat as before. A match started from a lobby still starts the same way. Only drawing changes: settings, matches, saves and replays are not affected.
