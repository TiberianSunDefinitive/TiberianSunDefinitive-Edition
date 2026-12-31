---
key: Building3D
summary: Deprecated 3D building toggle; structures with .TSM models always use the 3D building renderer.
no_effect: true
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Video]` in `sun.ini` and ignored. Structures with registered `.TSM` models under `HD\Buildings\` always render as real-time lit 3D meshes with articulated sub-nodes and cast shadows without affecting simulation state or multiplayer sync.

In `HD\Buildings\buildings.ini`, setting `Turn=1`, `2` or `3` turns a structure's model and its lamps by that many quarter-turns around its draw point, east towards north, so structures that differ only in facing can share one model file.
