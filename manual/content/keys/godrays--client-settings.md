---
key: GodRays
scope: client-settings
label: Volumetric god rays
when_omitted:
  kind: value
  value: "On"
---

Read from `[Video]` in `sun.ini` and persisted by **Options → Video → World and Effects → God rays**. Toggles world-locked volumetric light shafts in the GPU world view across all weather states (clear sun, twilight, moonlight, overcast, rain, snow, dust, ion storms, and lightning flashes):

- `On` (default, also accepts `1`, `Yes`, `True`, and legacy `AirLight` / `Beams` / `Both`): renders world-locked occluder-anchored air-light shafts in the world-lighting pass.
- `Off` (also accepts `0`, `No`, `False`): disables volumetric god rays.
