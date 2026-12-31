---
title: Single HD grounds can be replaced by small files
category: feature
release: 26.12.21
targets:
- type: key
  id: HdArtwork
  effect: changed
---

A file named `ground_<name>.hdg` beside a `ground.hdg` replaces the grounds it holds, such as the pavement, and leaves the others as they are. Several are read in the order of their names, and the last one wins. It has the same layout as `ground.hdg`.
