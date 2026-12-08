---
key: GodRays
scope: client-settings
label: Volumetric god rays
when_omitted:
  kind: value
  value: "Beams"
---

Read from `[Video]` in `sun.ini` and persisted by **Options → Video → World and Effects → God rays**. Selects the volumetric light-shaft mode in the GPU world view across all weather states (clear sun, twilight, moonlight, overcast, rain, snow, dust, ion storms, and lightning flashes):

- `Off` (also accepts `0`, `No`, `False`): disables volumetric god rays.
- `Beams` (default, also accepts `2`): renders directional volumetric light beams cast across cliffs, tall structures, dense Tiberium fields, and drifting atmospheric gusts.
- `AirLight` (also accepts `Air-Light`, `MethodA`, `A`, `1`): renders occluder-anchored air-light shafts in the world-lighting pass.
- `Both` (also accepts `A+B`, `3`): enables both `AirLight` and `Beams` together.
