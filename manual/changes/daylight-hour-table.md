---
title: Light the day by the hour and let weather modify it
category: feature
release: 0.2.11
targets:
- type: system
  id: ion-storms
  effect: changed
---

Under the Definitive rules the day-night clock now gives 12 hours of light, from 06:00 to 18:00, with an hour of twilight each side, and it replaces the map's own ambient and tint instead of adding to them. The map's lighting only chooses when the clock starts: a dark map, or a dim one with a blue tint, starts at 21:00, a warm map at 16:30, any other between 07:00 and 10:00. Weather only darkens, greys and cools the hour; it never changes the hour. Ion storms take the hour's light with the storm on it rather than the map's `IonAmbient`. The night accuracy penalty follows the new clock. Saves made before 0.2.11, `[Weather] DayNight=no` and the Classic and CnCNet rules keep the map's own lighting.

In the GPU world view the sun's colour and strength, the darkness of painted shadows and a colour ramp on the darkest and brightest tones follow the hour and the weather, and painted shadows grow up to 30 percent longer along their own direction at sunrise and sunset. Fog comes on some mornings and on maps with `[Weather] Type=Fog`; it is only drawn and does not cut sight. Tiberium fields and, around midday, sand shimmer with heat. Ion storms bring heavier rain and short bursts of interference on the picture. The Developer page gains sliders for the time of day look, fog and haze, ion storm interference and ground variation.
