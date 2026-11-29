---
title: Add the Horde Defence level bar, tags, banners, team row and edge arrows
category: feature
release: 0.2.6
targets:
- type: system
  id: sidebar
  effect: changed
- type: format
  id: save-games
  effect: changed
---

The Horde Defence tracker shows a bar of the level's soldiers killed beside ENEMIES LEFT, a row naming what the level running or warned brings (WALL BREAKERS, FLYERS, VETERANS or ELITES, AIR DROP), the local player's horde kills and tech level, and in a match of two or more players one pip per player, struck through when that player holds no Construction Yard. Banners under the tracker announce a level's start with its soldier count, a level cleared with the credits paid, a tech step and a player losing the last yard, one after another, three seconds each. While spawn segments are warned or letting soldiers in, a chip in the horde's colour at the edge of the view points at each one that lies off screen. The Tab score card adds LEVEL and HORDE KILLS columns and the score screen LEVEL REACHED and HORDE KILLS rows. Observers see the tracker, banners, team row and arrows.

Saves carry the level each player reached when it went out (save format 0x000222).
