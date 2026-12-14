---
key: WorldSharpen
scope: client-settings
label: "Zoom sharpening"
see_also: ["system:developer-mode"]
when_omitted:
  kind: value
  value: "0"
---

Read from `[Developer]` and used only while `[Debug] Developer=yes`, in the GPU world view, while the camera zoom magnifies the battlefield. A percentage from 0 (off) to 100, in steps of 10: contrast-adaptive sharpening of each battlefield texel before it is magnified, so at a whole zoom every texel stays one flat block. For example `WorldSharpen=50` gives a moderate sharpening. It acts with `WorldScaler` set to `None`, `PixelAA`, `CatmullRom` or `Lanczos2` (on the vehicles only with the two vehicle filters); the edge and pattern scalers draw without it. The interface is not sharpened. It changes only what is drawn. The row "Zoom sharpening" on the Developer options page (page 2) writes it back to `sun.ini`.
