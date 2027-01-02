---
key: Cliffs3D
scope: client-settings
label: "3D cliffs and retaining walls"
when_omitted:
  kind: value
  value: "no"
---

Set `Cliffs3D=yes` in the `[Video]` section of `sun.ini` to draw supported cliff faces and retaining walls with the installed terrain meshes. The GPU world view and 3D buildings must be active. Water keeps its animated surface. Unsupported pieces and missing kits use the original terrain art. Set `Cliffs3D=no` to use that art throughout. This option only changes how terrain is drawn.
