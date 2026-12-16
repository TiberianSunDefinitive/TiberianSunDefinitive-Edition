---
title: Settled picture settings are fixed and leave the options screen
category: feature
release: 26.12.17
targets:
- type: system
  id: v2-shell
  effect: changed
- type: key
  id: LampPostColor
  effect: removed
- type: key
  id: SunShading
  effect: removed
- type: key
  id: SunShadingStrength
  effect: removed
- type: key
  id: Weather
  effect: removed
- type: key
  id: SkyClouds
  effect: removed
- type: key
  id: AtmosHaze
  effect: removed
- type: key
  id: AtmosMist
  effect: removed
- type: key
  id: AtmosSandDrift
  effect: removed
- type: key
  id: AtmosRelief
  effect: removed
- type: key
  id: AtmosPatches
  effect: removed
- type: key
  id: AtmosTiberiumGlow
  effect: removed
- type: key
  id: AtmosDew
  effect: removed
- type: key
  id: AtmosDust
  effect: removed
- type: key
  id: ContactShadows
  effect: removed
- type: key
  id: SinkingLaserTurrets
  effect: removed
---

These picture settings are no longer settings. The game always draws them one way, their rows are gone from the Video options, and old `[Video]` entries in `SUN.INI` are ignored:

- each lamp post shows its own colour;
- sun shading and shadows are on, at full strength;
- the weather is Varied and the sky clouds are Light;
- haze, dawn mist, sand drift, ground relief, ground patches, Tiberium glow by day, dew at dawn and dust by day are on;
- contact shadows are Low, and idle Nod laser turrets lower into their base.

A player who had left the weather at Light or the sky clouds at Faint, the old defaults, now gets the stronger look.
