---
title: Light the lamps and glowing plants of the Pacific Northwest at night only
category: feature
release: 26.12.20
targets:
- type: key
  id: IsLightEnabled
  scope: terraintype
  effect: changed
---

In the Pacific Northwest theater, terrain objects with `IsLightEnabled=yes` come on at dusk and go out at dawn; they lit the ground all day and hardly showed at night. In the GPU world view a lamp throws a pool of warm light where its arm hangs, which falls on units and is stopped by walls, and its head glows. A glowing plant lights a smaller circle round itself in the color of its tints, also one that Tiberium has changed during the match.

The windows and lamps found in a building's 8-bit picture go by the colors it is drawn in: for a building with [`TerrainPalette=yes`](/keys/terrainpalette/) those of the ground, so its grey posts and brown steps stay dark. Such a building with an HD picture shines by the panes marked lit in the frame it shows, and stays dark without any.
