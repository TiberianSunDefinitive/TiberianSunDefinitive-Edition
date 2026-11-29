---
title: Choose the next campaign mission on a v2 map of the Earth
category: feature
release: 0.2.0
targets:
- type: system
  id: campaign-progression
  effect: changed
---

After a campaign mission is won, the next mission is now chosen on a v2 map of the Earth instead of the 640 by 400 map-selection movie. Every Tiberian Sun and Firestorm mission, GDI and Nod and every branch, is placed where its story happens. The camera starts on the mission just won, then flies along the great circle to the next missions and pulls back for long flights. A course is then plotted to each choice. The campaign so far is drawn as a path of completed missions, with a log beside the map.

Each screen shows who holds what: GDI-held ground in amber, Nod-held ground in red, and the regions on offer hatched in green. On Tiberian Sun screens the reticle stands where the original put it. While the camera flies, the ground that changed hands since the last screen sweeps over, spreading out from the mission just won. Click anywhere in a region, or on its marker, to choose it. When a region has focus, its original line types itself out in green in a panel at the bottom, and EVA or CABAL reads it, as before.

Each choice is a marker with its number and mission code. The list on the right shows each mission's name, where it takes place and the first line of its briefing. Choose with the mouse, the arrow keys, Tab or the number keys. Enter, **Proceed** (GDI) or **Execute** (Nod), or clicking the chosen marker again, goes on to the mission briefing. **Replay** flies the course again, and Enter or Esc skips the flight. The screen is dressed for the player's side like the briefing: GDI amber with EVA, Nod red with CABAL. The map-selection music, sound effects and the stage voice overs still play.

Which missions follow which is still decided by `MAPSEL.INI` (`MAPSEL01.INI` for Firestorm), exactly as before. The old screen is still used when the v2 screens cannot draw.

The territories come from `Shell\CAMPAIGNMAP.TXT`. Who held which ground on each Tiberian Sun screen is read from the original map-selection art, but the shapes are drawn from geography: each territory is made of whole provinces, follows the 1:10m coast exactly and has smoothed borders inland, so a territory is never cut by the edge of the old 640 by 400 picture and has no holes or stray scraps. Firestorm's map-selection art is not in the installed files, so its screens show the region of the next mission and the missions already won, drawn the same way. `modernization\tools\territories` builds the file; `modernization\docs\mission-select-territories.md` has the method.

The Earth is drawn from `Shell\EARTHVEC.BIN`: Natural Earth 1:10m land, lakes, country borders and US, Mexican and Canadian state lines, with the offshore contour rings. The screen fills and strokes it at the display's own resolution whenever the camera moves, choosing a level of detail that keeps it within half a pixel, so the closest view is sharp at 4K. `modernization\tools\make_earth_vectors.py` builds the file. `Shell\EARTHMAP.PNG`, from `make_earth_map.py`, is used only when the vector file is missing. Territory edges are now traced smoothly at 0.015 degrees and cut to the 1:10m coast.

The place for each mission is listed in `code\shellmapsel.cpp`; a place marked `~` is approximate because the story does not name it. A `[Locations]` section in `Shell\MISSIONMAP.INI` can move a mission or add one, for example `GDI5A=25.54,-103.41,Torreon, Mexico`.
