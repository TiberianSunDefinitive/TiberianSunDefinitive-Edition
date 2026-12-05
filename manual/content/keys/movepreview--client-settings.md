---
key: MovePreview
scope: client-settings
label: "Move preview"
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Options]`. With it on, holding the order button on open ground for 0.3 seconds with two or more units selected shows a flat green ghost of every unit on the cell it will be sent to; releasing the button gives exactly the orders shown, and Escape or the other mouse button drops the order. Ghosts are not drawn on shrouded cells and appear only with the GPU world view. It affects only the local player's input and drawing. The Mouse options row "Move preview" writes it back to `sun.ini`.
