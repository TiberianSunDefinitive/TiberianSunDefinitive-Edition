---
title: Trees and plants sway and shade by their own structure
category: feature
release: 26.11.9
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view the wind sway of trees and Tiberium plants now follows each sprite's own drawn structure: the foot and the lower trunk stay planted, the trunk head bends a little, and the crown moves more toward its top and outer branches, instead of every row shearing by one height formula. A wide bush or Fona blob moves from its foot up. The crystal pulse on Tiberium plants rises from the planted foot. The baked shading maps for trees and plants split trunk from crown (a rounded trunk, a rounded crown, twigs and the rims of gaps not shaded like solid body), so the sun and lamps shade them as parts and not as one lump. The shading part needs the rebaked `OBJECTS.MATP`.
