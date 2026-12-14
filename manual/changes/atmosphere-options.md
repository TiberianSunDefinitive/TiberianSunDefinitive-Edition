---
title: Add eight atmosphere options for Temperate and Desert maps
category: feature
release: 26.12.13
targets:
- type: key
  id: AtmosHaze
  effect: added
- type: key
  id: AtmosMist
  effect: added
- type: key
  id: AtmosSandDrift
  effect: added
- type: key
  id: AtmosRelief
  effect: added
- type: key
  id: AtmosPatches
  effect: added
- type: key
  id: AtmosTiberiumGlow
  effect: added
- type: key
  id: AtmosDew
  effect: added
- type: key
  id: AtmosDust
  effect: added
---

Temperate and Desert maps get their own atmosphere in the GPU world view, in eight options that are all on by default. The third page of the Video options has a row for each, with a hover text: under Atmosphere: air, Haze (a thin standing veil, blue-grey on Temperate, warm on Desert), Dawn mist (low banks at dawn and at night, Temperate) and Sand drift (fine sand along the ground with the gusts, Desert); under Atmosphere: ground, Ground relief (sunlit ground warmer and shade cooler in the map's own colours), Ground patches (large still patches of damp or sun-bleached ground), Tiberium glow by day, Dew at dawn (Temperate: open ground darker and a little more saturated, and wet roads, grass and objects) and Dust by day (Desert: a pale buff film on open ground, roads, vehicles and structures). The dew and dust film leaves the raised rock faces of cliffs alone. Dust, and the dew on open ground, grass and roads, are drawn in the Modern HD visual mode only; the other six options draw in the Classic 1999 visual mode too.

All eight read the hour of the drawn world, the one the sun and the shadows follow, and give way to the weather's events as the rest of the atmosphere does: a storm thins them, rain or a dust storm takes over the wetness and the dust, and the glow by day stops during an ion storm. With the Weather row Off none of them draws. Mutated maps and the snow theatres keep their own look and are not changed. A map that names its environment with `[Weather] Environment=` or a random map's `Biome=` gets the options of that environment.

Each option is kept in its own `[Video]` key in `SUN.INI` (`AtmosHaze`, `AtmosMist`, `AtmosSandDrift`, `AtmosRelief`, `AtmosPatches`, `AtmosTiberiumGlow`, `AtmosDew`, `AtmosDust`, default `yes`). They only change what this player sees: saves, replays and multiplayer are unaffected. The development builds' hidden `[Debug] AtmosDemo*` keys are gone.
