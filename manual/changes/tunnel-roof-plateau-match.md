---
title: Tunnel entrance roofs take the plateau's light, sun shadow and ground
category: fix
release: 26.12.14
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

The roof over a tunnel entrance was lit as one piece from a single cell's light and shaded as one piece by the sun, and it lacked the ground tint, wear and ambient darkening the plateau around it carries, so its rubble edge stood out from the ground it meets. The roof is now lit and shaded pixel by pixel from the plateau it stands on, and its rubble and ground band takes the same ground tint and darkening as the plateau beside it. The concrete slab and the dark tunnel mouth stay as the art draws them. The change is drawing only, so recorded games and saves are unaffected.
