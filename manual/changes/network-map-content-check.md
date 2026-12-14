---
title: A network guest's own copy of a map is checked by content
category: fix
release: 26.12.13
targets:
- type: system
  id: network-packet-validation
  effect: changed
---

A loose map with no `[Digest]` section (an `.MPR` file or a loose `SS_*.MAP` arena) is now listed with a digest of its whole file. A guest uses its own copy of such a map only when that copy's content gives the same digest; otherwise the map is downloaded from the host. Since 26.12.12 a guest's copy was used whenever its name and size matched, so a changed copy was used and the match then stopped at the start with "Scenarios do not match". Maps with a `[Digest]` section and the game's own maps are matched as before.

A guest also no longer writes a host's overlong map name past the end of its buffers when it receives a map preview or the game options.
