---
title: Show structures at their art's full detail when the camera is zoomed in
category: feature
release: 26.12.17
targets:
- type: system
  id: rendering
  effect: changed
- type: key
  id: ZoomDetail
  effect: added
---

Structures, their animations and fortified buildings whose true-color artwork is two or four times the original size now
show that detail while the camera is zoomed in. Before, the artwork was reduced to the original size first and the zoom
enlarged the result. Light, house color, shadows, fog, smoke, damage and night lights are those of the normal picture,
and units and effects in front still cover the structure.

At normal zoom the picture is as before. Artwork at the original size, shadows, and cloaked or translucent objects keep
the enlarged look. The graphics card holds the artwork in about 200 MB, 100 MB when little memory is free, and lets go of what was unused
the longest when that is full; with less than
400 MB free the detail stays off.

The Full detail when zoomed row on the video options page, kept in `[Video] ZoomDetail=` (default `yes`), turns it off.
None of it touches the simulation, saves or multiplayer.
