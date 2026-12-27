---
title: Add the Pacific Northwest theater
category: feature
release: 26.12.20
targets:
- type: key
  id: Theater
  effect: changed
- type: format
  id: theater-control
  effect: changed
---

Pacific Northwest, a rain forest coast with art of its own, stands beside the temperate and snow theaters. A map asks for it with `[Map] Theater=PACIFICNW`. Its tiles have the numbers, shapes and heights of the temperate ones, and a piece of art it has no file for is drawn from the temperate file, in the colors it was painted for.

Where the theater's control file or one of its three archives is missing, the game does not offer the landscape: such maps are left off the multiplayer lists, and a map, a saved game or a network game that asks for it is refused with a message. In multiplayer every player needs the same files: the match check refuses a player whose tiles stand for other ground.
