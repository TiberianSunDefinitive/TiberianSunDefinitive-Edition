---
title: Draw garrisoned buildings from their own fortified artwork
category: feature
release: 26.12.17
targets:
- type: system
  id: rendering
  effect: changed
- type: key
  id: GarrisonArt
  effect: added
---

A civilian structure that holds soldiers is now drawn as a fortified version of itself where a drawing exists for its
art, the theatre and its health state: sandbags, crates, shutters and roof trim set into the building, and a banner on
the wall. The trim and the banner take the holder's house color. GDI's banner shows the ringed eagle in a box border,
Nod's the scorpion tail between double bands; a neutral or mutant holder, or any other side, has plain cloth. The mark is black, or
white on dark colors such as blue.

The drawing takes the place of the sandbag ring, the window plates, the roof band and the roof flag. The occupant pips,
the muzzle effects, the shadow, the damage fires and the selection stay as they were, and the structure keeps its
footprint, height and click area. Vehicles pass in front of and behind the structure as before.

Where a drawing is missing, the structure keeps the sandbag ring, window plates, roof band and roof flag. That holds for a damaged
structure whose damaged drawing is missing, and for a cloaked one.

The Fortified buildings row on the video options page, kept in `[Video] GarrisonArt=` (default `yes`), turns the
drawings off. None of it touches the simulation, saves or multiplayer.
