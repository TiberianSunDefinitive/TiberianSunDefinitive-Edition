---
key: IsAmbient
scope: client-settings
label: "Ambient sounds"
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Audio]`. With it on, the ambient sound layer plays: engines, movement and the sounds of the base and the surroundings, mixed by the level rows of the Audio page's AMBIENT group. It is on by default; `IsAmbient=no` turns it off. The options row "Ambient sounds" (Audio page, AMBIENT group) writes it back to `sun.ini`.
