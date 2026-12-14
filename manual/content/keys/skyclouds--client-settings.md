---
key: SkyClouds
scope: client-settings
label: "Sky clouds"
when_omitted:
  kind: value
  value: "Faint"
---

Read from `[Video]`, in the GPU world view, as `Off`, `Faint` or `Light`; any other text reads as `Faint`. With `Faint` or `Light` a thin, mostly see-through layer of high cloud drifts between the camera and the battlefield, along the weather's wind and on the game clock, lit by the hour and giving way to overcast, rain, snow, dust storms, fog and the ion storm. It is drawn over units, structures and effects and under the shroud and the interface. With `Off`, or with the GPU world view off, nothing is drawn. It changes only what is drawn. The options row "Sky clouds" (Video page 1, World and Effects) writes it back to `sun.ini`.
