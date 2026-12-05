---
title: Generate ground transition tiles from masks
category: feature
release: 26.12.2
targets:
- type: format
  id: scenario-terrain
  effect: changed
---

`LATGEN.INI` declares ground families whose transition tiles the game makes itself: each of the fifteen pieces takes its pixels from the plain tiles of two grounds, as a mask picture (`alphlat01.png` to `alphlat15.png`: white the new ground, black the ground it meets, blue outside the tile) says. A family is a tile set of 16 tiles appended after the theatre's own sets, so no existing tile number moves. A map maker places the set's first tile; the game picks the piece for each cell from its four neighbours when the map loads, as it does for the stock sand, grass and rough ground. A piece has the land type, height and flags of the new ground's plain tile.

The first family is "Sand/Green LAT" in the temperate theatre: sand that meets grass directly, without the strip of clear ground the stock sand and grass pieces leave between them. Stock sand runs into it and stock grass runs up to it. It is tile set 87, tiles 1050 to 1065, the numbers that follow the sets of the FinalSun map editor's `temperat.ini`.

Whenever a theatre with generated sets loads, the game brings `Cache\LatGen\editor\<THEATRE>` up to date with the sets' tile files and the `[TileSetNNNN]` sections for the map editor's theatre file.

Stock maps and saves are unchanged. Every machine in a match needs the same `LATGEN.INI`; it is part of the data the lobby compares.
