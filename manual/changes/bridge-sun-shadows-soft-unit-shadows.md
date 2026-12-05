---
title: Elevated bridges cast sun shadows, and every painted shadow has a soft edge
category: feature
release: 26.12.2
targets:
- type: key
  id: SunShading
  effect: changed
---

With the GPU world view and `[Video] SunShading=` on (the "Sun shading" row), an intact elevated bridge, road or rail, casts the sun's shadow onto the water and the ground under and beside it, at the hour's direction, length and darkness, like the cliffs. The span is a deck with open air under it: sunlight reaches the water under the side of the span that faces the sun, and the shadow lies on the far side, its edge softer the farther it falls from the deck. The deck, its rails and the bridge heads take no shadow of their own span, and a unit on the deck is not shaded by it. A span that is destroyed stops casting at once and a repaired one casts again. A bridge under shroud casts nothing. While this shadow is drawn the deck's painted shadow is not, so the ground is not darkened twice; under an east-west span the water on the near side is now lit where the art painted shade.

The painted shadows of vehicles (voxel and sprite), infantry, aircraft, trees, walls and other overlays now have the soft edge structures had: sharp at the caster's foot and widening to at most 4.5 pixels along the shadow, and soft all round under an aircraft or jumpjet in flight, the more the higher it flies. With the option off nothing changes.
