---
key: WorldScaler
scope: client-settings
label: "Experimental zoom filter"
see_also: ["system:developer-mode"]
when_omitted:
  kind: value
  value: "None"
---

Read from `[Developer]` and used only while `[Debug] Developer=yes`, in the GPU world view, while the camera zoom magnifies the battlefield. `None` keeps the standard zoom (whole zooms point sampled, sharp bilinear between). The other names pick an experimental filter for the magnified battlefield: `PixelAA`, `CatmullRom`, `Lanczos2`, `CatmullRomVehicles` and `Lanczos2Vehicles` (the two kernels on voxel vehicles only), `xBR`, `xBRNoBlend`, `xBRDedither`, `xBRZ`, `HQ2x` and `HQ4x`; an unknown name reads as `None`. For example `WorldScaler=xBRZ` rounds the diagonal edges of the classic art at any zoom. During a zoom the filter follows the same camera position as health bars and selection brackets. Once the zoom settles, scrolling moves the filtered picture in whole screen pixels. It changes only what is drawn. The row "> Experimental" on the Developer options page (page 2, shown when `[Debug] Developer=yes`) writes it back to `sun.ini` and beside it always shows a demo picture of the chosen filter beside the same picture with the filter off (with `None`, the unfiltered picture alone).
