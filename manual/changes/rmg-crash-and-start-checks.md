---
title: Random map generator no longer crashes the skirmish screen and checks every start
category: fix
release: 26.12.14
targets:
- type: system
  id: map-generation
  effect: changed
---

The skirmish screen could crash while drawing the preview of a generated map
after the map list had prepared mode maps or previews; the preview drew walls
and veins with a house that had already been deleted. Generated maps now give
every player a start that shares a land path with the first player's start and
keeps a least distance from the other starts (10 to 16 cells, by map size and
player count). A seed whose terrain allows no such layout is reported as not
built instead of producing a cramped map or crashing; such a map is not saved
or cached, and a game started from it stops with the scenario load error. A
generator file read at game start is held to the same ranges as the screen,
including at most eight players. The SURPRISE button now turns Tiberium life
on about half the time instead of almost always. Maps from some existing seeds
differ from before.
