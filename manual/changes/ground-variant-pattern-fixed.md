---
title: Ground tile variants no longer change between launches
category: fix
release: 26.11.15
targets: []
---

Clear ground that has more than four tile variants picked them from a pattern built the first time it was needed, from the shared visual random stream. The pattern therefore differed from one launch to the next, and with it the number of ground extras and a few hundred pixels of the picture. The pattern now comes from a fixed generator, so the ground depends only on the map and the options. The radar's terrain colours use the same pattern.
