---
title: Random map previews build faster and no longer show another map's picture
category: fix
release: 26.12.14
targets:
- type: system
  id: map-generation
  effect: changed
---

The skirmish screen's map generator no longer draws eight in-between pictures
of the map that nobody sees, and redraws its progress ring at most ten times a
second; a preview build takes a third to a half less time than before. A settings change
that the old preview cache could not tell from another one (for example one
more cliff with a seed two lower) no longer shows the cached picture of the
other map: generated maps are now named by a 64-bit hash of every setting that
changes the map or its picture, including day and night and ion storms. The
preview cache drops pictures of older generator versions, and a cached picture
is copied back rather than decoded and written again. A setting put back
before the preview caught up, or a slider held at its value, starts no new
build. Live preview
judges a map size it has not built yet from its size, keeps the slowest build
seen, and is no longer switched back on by a cached map. The generated map's
identity in the lobby changed with the new hash, so players must use the same
build to share a generated map. The generated maps themselves are unchanged.
