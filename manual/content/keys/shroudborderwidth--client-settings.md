---
key: ShroudBorderWidth
scope: client-settings
label: "Map border fade"
when_omitted:
  kind: value
  value: "0.25"
  note: The soft map edge then starts 0.375 cells inside the playable edge.
---

Read from `[Video]` in `sun.ini`, in cells (`0` to `5`, default `0.25`): how far into the playable area the shroud closes at the map edge. The options screen row "Map border fade" sets it from `0` to `5` and writes it back.

In the GPU world view the shroud is complete on the line through the centres of the outermost playable cells, so no ground outside the playable area shows. Its feather width inside the playable edge is `clamp(0.25 + 0.5 * max(ShroudBorderWidth, 0), 0.25, 3.0)` cells: `0` ("Off") keeps a `0.25`-cell (about 12 px) subtle edge, the default `0.25` gives `0.375` cells, and `5` gives `2.75` cells (capped at `3.0`). At the top, the soft edge rises to follow lifted ground and cliff faces across the top `32` half-cell rows so tall cliffs on the first playable rows stay in view; at the bottom, it tracks where elevated columns end. Without the GPU world view the value is the width of the classic border fade.
