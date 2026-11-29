---
title: Keep sonic and laser depth walks inside the buffer
category: fix
release: 0.2.0
targets: []
---

Sonic and laser drawing no longer take the linear depth-buffer fast path when a
row is out of the tactical depth surface or the depth ring is rotated. The old
end-address check could still pass after `Get_Buffer_Offset` had returned the
discard word, and a linear `zptr` walk then read unmapped memory. Depth columns
are also indexed from the tactical origin, matching the rest of the renderer.
