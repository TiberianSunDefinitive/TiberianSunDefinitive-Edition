---
key: Building3D
summary: Enables the real-time GPU 3D building renderer in the Modern HD world view.
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Video]` in `sun.ini`. When `yes` and `HdArtwork=yes`, structures with registered `.TSM` models under `HD\Buildings\` render as real-time lit 3D meshes with articulated sub-nodes and cast shadows without affecting simulation state or multiplayer sync.
