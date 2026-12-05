---
title: Group move preview and shape-keeping formation
category: feature
release: 26.12.1
targets:
- type: key
  id: MovePreview
  effect: added
- type: key
  id: GroupMoveFormation
  effect: added
---

Holding the order button (left in the classic click scheme, right in the modern one) on open ground for 0.3 seconds with two or more units selected shows a flat green ghost of every unit on the cell it will be sent to. While the ghosts show, moving the pointer moves them; it starts no box selection and no scroll. Releasing the button gives exactly the orders shown, unless a shown cell has become blocked, and the ghosts vanish at once. Escape or the other mouse button drops the order. Ghosts are not drawn on shrouded cells and appear only with the GPU world view. The Mouse options page has a row for it (`MovePreview` in `[Options]` of `SUN.INI`, on without the key).

A group ordered to move on open ground now keeps its shape and spacing around the clicked cell, instead of packing round it; a group spread wider than a few cells is drawn in while keeping its shape, and a unit whose spot is blocked takes the nearest free cell. `GroupMoveFormation=yes` in `[General]` of the game rules sets it; `no` restores the original spread. The cells are worked out on the machine of the player who clicks and sent as ordinary orders.
