---
key: ShroudBorderWidth
scope: client-settings
label: "Map border fade"
when_omitted:
  kind: value
  value: "0.5"
  note: The soft map edge then closes over a cell and a half of the playable area's border.
---

Read from `[Video]` in `sun.ini`, in cells: how far into the playable area the shroud starts to close at the map edge. The options screen row "Map border fade" sets it from `0` to `5` and writes it back.

In the GPU world view the shroud is complete half a cell inside the outermost playable tips, and the view stops there, so no ground outside the playable area shows. The shroud closes over one cell more than this value at the sides and over half as many pixels at the top and bottom: `0` gives one cell, the default `0.5` a cell and a half, `5` six cells. At the top the line rises per column over raised ground and cliff art on the first playable rows, so that art stays in view. Without the GPU world view the value is the width of the classic border fade.
