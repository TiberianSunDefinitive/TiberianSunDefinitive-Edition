---
title: Waterfalls stay bright under the cliff shading
category: fix
release: 26.12.3
targets:
- type: key
  id: SunShading
  effect: changed
---

With the GPU world view and `[Video] SunShading=` on (the "Sun shading" row), the falling water of a waterfall is no longer shaded like the rock beside it. Water painted on waterfall pieces, and outside the snow theatre on the cliff/water, water cave and water slope pieces, takes no face shade of its own; the rock of the same pieces keeps it, with no seam between the two. The shadow of higher ground still falls on the falls and on the churned pool at their foot, but lighter than on rock and with a soft edge, so it never lies on them as a straight-edged slab; where the falls end beside plain rock, the lighter shadow fades in rather than stopping at a line. In the snow theatre the ground at the foot of the falls keeps the full shadow, since its painted ice cannot be told from foam. Lamps light the spray from every side at night. With the option off nothing changes.
