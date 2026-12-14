---
title: The World Domination Tour opens on the holotable
category: feature
release: 26.12.14
targets:
- type: key
  id: HoloShell
  effect: changed
---

When the main menu is a holotable, the World Domination Tour screen opens on it too: the menu crossfades into the tour and back. The tour is drawn over the holographic globe in full colour. GDI territory is amber and Nod territory red; each contested territory is hatched in the colour of the side pressing it, green for GDI and violet for Nod, by the last battle that opened it or else by its neighbours. Drag the globe to turn it, use the wheel to zoom, and click a contested territory to select it; a second click deploys, as Enter does. A held territory clicked on the globe shows in the information panel. Pointing at a territory shows its code, theatre, holder and name beside the cursor. Three theatre cards (F1, F2, F3) turn the globe to North America, Europe or East Asia and show each theatre's strip of GDI, front and Nod territory.

On the right, the FRONT panel lists the contested territories, and the information panel shows the territory in focus with its profile, its facts and its battlefield preview. With no territory in focus it shows a W3N dispatch: the last battle, who took it and where the front opened, the battles before it, and each theatre's front. The tour keeps its last twelve battles in `WDT.INI` (`[Tour] Log=`) for this; a new tour starts with an empty log. The menu's news bar leads with the last battle of the tour. The footer keeps the tour's controls: main menu, the status line, the AI level, change side, new tour and deploy. The side in the status box and the two side cards carry the GDI falcon or the Nod scorpion. The build number sits at the bottom right, under the footer. The selected territory row, the chosen theatre card and the panels' FRONT, INFO and SIDE labels are no longer white: they keep a dark ground tinted toward the scheme's accent (GDI's green, Nod's orange) with an accent bar on the left, the territory's number and the theatre's key in the accent; DEPLOY, a call to action, has its accent bar along the bottom. Names, titles, rows and the footer's status line too long for their place shrink, then scroll instead of being cut; longer descriptions and dispatches shrink so that no line is dropped; the counts keep their digits in place, and a button that cannot be used stays readable. Played as Nod, the screen wears Nod's colours, its highlights, the focus marks and the borders of hovered cards and buttons in CABAL's orange, and the W3N mark of the dispatch is copper-orange.

With `Options > Interface > Holotable menu` off, or if the GPU holotable pass cannot load, the flat tour map is unchanged. Only the screen's drawing changes: battles, saves and replays are not affected.
