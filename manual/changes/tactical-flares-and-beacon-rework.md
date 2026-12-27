---
title: Tactical lighting, emergency and landing flares and reworked map beacons
category: feature
release: 26.12.19
targets:
- type: key
  id: EmergencyFlares
  effect: added
- type: system
  id: gpu-world-view
  effect: changed
---

Adds a deterministic tactical flare system (4600K parachute illumination flares, crimson magnesium emergency road flares, and emerald/amber landing zone flares) alongside a visual and optical rework of both the drop-zone `BEACON` map asset and player team map beacons.

- **Drop-zone map asset (`BEACON.TC32`)**: Replaces the 25x27 drop-zone bollard with a 4x HD true-colour asset featuring a weathered hazard-striped steel base, caged Fresnel lens with emissive strobe frames, soft directional shadow, and synced cold-xenon GPU strobe lighting and optical flare (Classic 1999 mode keeps stock `BEACON.SHP`).
- **Team map beacon (`beacon.cpp`)**: Replaces the 2D stick-and-pennant marker with a folding-tripod military field transponder tinted to the owner's house colour, pulsing crown strobe (urgent double-strobe crimson cadence for *Need help here* and *Danger*), concentric tactical ground reticle, and translucent FieldHUD callout plate while never revealing shroud.
- **Upgraded landing & ambient emergency VFX**: Rebuilds `SMOKLAND` as a wind-sheared volumetric emerald signal smoke column with aircraft thruster downwash deflection and shadow-casting ground light; adds automatic landing flares for delivered match starts, Orbital Drop zones, and approaching dropships/carryalls; and adds ambient crash-site road flares and critical-damage/blackout structure emergency strobes controlled by Visuals -> `Emergency flares` (`[Video] EmergencyFlares`, default `yes`).
- **Usable tactical flares**: Adds synchronized `DropIllumFlare` and `DropEmergencyFlare` commands (`EventClass::FLARE_DROP`), the `IllumFlare` (`SUPER_ILLUM_FLARE`) support power type, infantry `FlareType=` / `Flares=` deployable carry, `LightCountersNightPenalty` integration so burning flares counter night accuracy penalties, and `SaveStamps::Tactical_Flares` (`0x00026A`) persistence.
