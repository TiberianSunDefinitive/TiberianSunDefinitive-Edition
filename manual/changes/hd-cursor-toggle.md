---
title: Give the vector pointers their own HD cursor row
category: feature
release: 0.2.28
targets:
- type: key
  id: VectorCursor
  effect: added
- type: key
  id: CursorScale
  effect: changed
---

`[Video] VectorCursor` (default yes) chooses between the vector pointers and the `MOUSE.SHP` artwork; the Controls page shows it as **HD cursor**. The **Cursor size** row now cycles Auto and 1x to 4x only, so a size change can no longer switch the vector pointers off. A negative `CursorScale` stored by an older build is read as Auto. **HD cursor** off with **Cursor size** 1x gives the original pointer at its own size.
