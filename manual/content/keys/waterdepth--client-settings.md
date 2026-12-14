---
key: WaterDepth
scope: client-settings
label: "Water depth"
when_omitted:
  kind: value
  value: "no"
---

Read from `[Video]`, in the GPU world view. With it on, shallow water next to a beach shows the bed under it, fading out about a cell and a quarter from the bank, while water beside cliffs, rocks, waterfalls, ice, bridge heads and the map edge is deep at once. A vehicle that stands in water (the amphibious APC's raft, a mod's ship) takes the water's colour below a waterline with a thin foam line. It is off by default because its cost at 3840x2160 has not yet been shown to stay within 2 percent of the frame. It changes only what is drawn. The options row "Water depth" (Video page 1, World and Effects) writes it back to `sun.ini`.
