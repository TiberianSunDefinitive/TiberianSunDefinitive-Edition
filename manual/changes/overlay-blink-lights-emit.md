---
title: Blinking structure lights on every structure emit light
category: feature
release: 26.11.9
targets:
- type: key
  id: Developer
  effect: changed
---

In the GPU world view the blinking and glowing lights drawn as separate animation overlays on structures now throw light and a flare at night on every structure, GDI, Nod and neutral. Before, only overlay pixels that were near white or a strong colour counted, so the Obelisk of Light, the Nod Pyramid, the power plants and several GDI structures drew their lights in palette entries the scan skipped. The scan now also reads the dim steps of the unit palette's lamp block (240 to 255) and, for a short list of overlays drawn in the owner's colour, the bright end of the house colour ramp. Each frame is read on its own, so the light and flare blink in step with the animation. Night, power, EMP, damage, shroud and the "Building lights at night" option gate them as they gate every other structure lamp. The eight lamps placed by hand on Nod structures are down to four: the Obelisk and the Pyramid are lit by their overlays.
