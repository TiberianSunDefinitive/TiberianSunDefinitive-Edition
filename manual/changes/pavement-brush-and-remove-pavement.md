---
title: Pavement brush marks only its own cells; Remove Pavement
category: feature
release: 26.12.1
targets:
- type: key
  id: PaveRemove
  effect: added
- type: system
  id: production
  effect: changed
- type: system
  id: v2-hud
  effect: changed
- type: format
  id: save-games
  effect: changed
---

While pavement is carried, the build area grid leaves exactly the brush's cells to the brush (one cell, or the dragged rectangle) instead of the old 4x4 pad, and cells that are already pavement or road are drawn as plain grid cells instead of blocked ones, since a stroke passes over them. Pavement's own edge pieces count as pavement, so a stroke over them is not charged again and their ground is not levelled.

With the HUD on, the text beside the cursor is replaced by a panel beside the sidebar: the stroke's size, cells, price, level work and any shortfall, and a short explanation of the click, the drag and the cost per cell. Without the HUD the text beside the cursor stays.

Remove Pavement (`GAUNPAVE`) sits beside Pavement in the sidebar, with the same pad, price per cell, build time and strokes. A click clears the cell under the pointer and a drag clears a rectangle up to 16 cells a side, each cleared cell paid at the cell price; cleared cells are shown amber. It clears the pavement tile and its edge pieces back to bare ground and moves no ground. Pavement under walls and structures stays. It goes through the same network order as painting and is never placed whole; computer players never build it. `PaveRemove=yes` on a `PaveLevels=yes` type turns it into a remove type. Saves carry the key (format `0x00023D`); an older save loads with it off.
