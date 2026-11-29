---
key: VectorCursor
summary: Whether the mouse pointers are drawn as the vector set or as the original artwork.
when_omitted:
  kind: value
  value: "yes"
---

Switched on, every pointer is drawn as shaded vector art at the display's own resolution, with a soft drop shadow. The game still picks the same pointer and animation step as with the original artwork. The vector pointers are 72 pixels on a picture 2160 pixels high, or 36 pixels for each step of [`CursorScale`](/keys/cursorscale/) above zero. Switched off, the pointers are the frames of `MOUSE.SHP`, enlarged by [`CursorScale`](/keys/cursorscale/).

Off with `CursorScale=1` gives the original pointer at the size the artwork was drawn at.

The Controls page of the options screen has an **HD cursor** row for this setting. The pointer changes at once.
