---
title: Check the random map preview a host sends before showing it
category: fix
release: 26.12.17
targets: []
credit:
- gunnarbeutner
---

In a LAN room, the preview of a host's random map arrives as a small packed image. The game trusted the sizes written in it, so a damaged or hostile preview could make the guest's game read and write outside its memory. The sizes are now checked against the bytes that arrived: a preview that does not fit is refused and the guest keeps the preview it had.

The download itself is checked the same way, for a preview and for a map a host sends: a file length of zero or above 32 MiB is refused, and a block that falls outside the file is ignored. A host's preview also no longer carries stray bytes of the host's memory in its unused palette entries.
