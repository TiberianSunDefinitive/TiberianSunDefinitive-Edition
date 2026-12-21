---
key: ZoomDetail
scope: client-settings
label: "Full detail when zoomed"
see_also: ["GarrisonArt"]
when_omitted:
  kind: value
  value: "yes"
---

Read from `[Video]` in `sun.ini`. With `yes`, an object whose `.TC32` artwork is 2x or 4x is drawn from the artwork's own pixels while the camera zoom magnifies the battlefield, in the light, color and weather of the normal picture. With `no` the artwork is reduced to 1x and enlarged with the rest of the battlefield. At normal zoom both look the same. Frames marked as shadows, cloaked and translucent objects, and 1x artwork always take the enlarged look, as does everything when the graphics card has less than 400 MB of video memory free. The options row "Full detail when zoomed" (Video, Lights and structures) writes it back. It changes only what is drawn.
