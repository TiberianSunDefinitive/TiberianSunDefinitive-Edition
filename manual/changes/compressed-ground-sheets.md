---
title: HD ground pictures are stored compressed
category: performance
release: 26.12.21
targets:
- type: key
  id: HdArtwork
  effect: changed
---

`ground.hdg` and its `ground_<name>.hdg` files have a second layout (version 2) that keeps the colour of a ground as BC7 and its height as BC4, with every smaller size included. The graphics card uses them as they are: a ground takes 8 MB of its memory instead of 22, and 8 MB on disk instead of 21. Files of the first layout still work, but take more graphics memory than before, and all ground files of one folder need the same layout. `tools/ground_compress` turns the first layout into the second.
