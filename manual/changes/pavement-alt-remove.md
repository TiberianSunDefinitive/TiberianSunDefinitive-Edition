---
title: Hold Alt over Pavement to remove pavement; Remove Pavement leaves the sidebar
category: feature
release: 26.12.3
targets:
- type: command
  id: fixed:alt-remove-pavement
  effect: added
- type: key
  id: PaveRemove
  effect: changed
- type: system
  id: production
  effect: changed
- type: system
  id: v2-hud
  effect: changed
---

Remove Pavement (`GAUNPAVE`) is no longer a sidebar item. Removing pavement is now a mode of the Pavement brush: while a finished Pavement pad is on the cursor, holding Alt turns the brush into Remove Pavement at once, and letting go turns it back. In remove mode the cells a stroke clears are shown red-amber, the build area grid marks the pavement it would clear, and a click clears the cell under the pointer or a drag clears a rectangle up to 16 cells a side, each cleared cell paid at the cell price. The pad stays on the cursor after a removal, so you can switch between paving and removing without building another pad. Pavement under walls and structures stays, and no ground is moved.

The HUD panel beside the sidebar says "Drag to pave. Hold Alt to remove pavement." and the cell price while you pave, and shows REMOVE PAVEMENT with "Drag to clear pavement." and the cell price while Alt is held. Without the HUD the text beside the cursor says the same.

A cleared cell now takes its own edge piece as well as its neighbours', so a cleared cell between remaining pavement joins it cleanly.

The removal goes through the same network order as painting, with a remove flag, so it stays in step in multiplayer. `PaveRemove=yes` still turns a `PaveLevels=yes` type into a remove-only type, and saves from 26.12.1 and 26.12.2 that hold a Remove Pavement pad keep it and load as before.
