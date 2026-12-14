---
title: Drop the side's name from the HUD head and show one no-radar face
category: feature
release: 26.12.14
targets:
- type: system
  id: sidebar
  effect: changed
---

The head of the sidebar no longer names the side: the faction emblem and the words GDI or NOD are gone, and the
match clock (with its weather word and the local time) takes the whole row. A spectator's head is unchanged: it
still shows OBS and the house being watched.

While no radar is active the radar pane now shows the same face for both sides: the end screen of the transmission
window (a drifting grid, perspective lines running toward the viewer, a sweep and corner ticks) with the side's
emblem in the middle, in place of the EVA or CABAL portrait over grey static. The emblem is in the house colour (an
observer's is grey), and the grid and ticks take the same colour; with the House-colour logos option off the emblem
keeps its classic colours and the grid the HUD's accent. Why the radar is down (no radar building, low power,
jammed) is a small caption at the foot of the pane; for low power it and the pane header's OFFLINE are in a lighter
red. While the radar powers up or collapses, the emblem shows through the static and goes with it.
