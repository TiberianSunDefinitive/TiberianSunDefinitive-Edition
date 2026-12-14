---
title: The black line along front tunnel entrances is gone
category: fix
release: 26.12.13
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In 26.12.12 a thin black line ran along the far edge of the roof over every tunnel entrance that faces the camera, in every theatre: the roof was drawn too far back and lost its outer rows to the tunnel's dark interior art. The roof is drawn at its theatre's depth again, as in 26.12.11, so the line is gone, in the game and on the rendered map previews. Games saved in 26.12.12 show the fix too once loaded, and the change is drawing only, so recorded games and saves are unaffected.

The ground around the entrances (the roof's colour against the plateau beside it, and the pale or dark blocks at the back views) is not changed by this fix.
