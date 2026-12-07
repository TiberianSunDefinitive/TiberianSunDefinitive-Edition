---
title: TD/WDT and aircraft lightmaps, weapon/stream flashes, and Game_Seconds() world FX timers
category: feature
release: 26.12.8
targets:
  - type: system
    id: gpu-world-view
    effect: changed
  - type: key
    id: HeadlightBeams
    effect: changed
---

Expands vehicle, infantry, aircraft, structure, and combat illumination and aligns remaining world FX timers to game time:

- **TD, WDT, infantry, aircraft, and structure lightmaps**: adds headlight and lamp definitions for Tiberian Dawn vehicles (`TD1TNK`, `TD2TNK`, `TD4TNK`, `TDJEEP`, `TDM113`, `TDMLRS`, `TDARTY`, `TDFTNK`), Nod `NMCV`/`NLPST`, corrected `REPAIR` bounds, expanded `HEADBEAM_TYPES` (`PICK`, `CAR`, `WINI`, `BUS`, `TRUCKA`, `TRUCKB`, `TDJEEP`, `TDM113`, `MCV`, `NMCV`, `REPAIR`), `13` additional infantry types (`WEEDGUY`, `CYC2`, mutants, heroes), `8` aircraft (`VLF_AIRCRAFT`: ground wash, pulsing wingtip nav lights, landing nose light, and tail strobe), and `17` structure lamps across `NAGATE_A`/`B`, `NALASR`, `GARADR`, `GAAIRS`, and `GADROP`.
- **Stream, muzzle, and warhead flashes**: adds clustered `GPU_LIGHT_POINT` illumination for `FireStreamSys`, `ChemSpraySys`, and `RailgunSys` particle streams (`Tactical::Render`), weapon-tinted muzzle flashes for sonic, railgun, electric, laser, chem, and plasma fire (`TechnoClass::Fire_At`), and warhead-tuned detonation flash envelopes for `AP`, `ORCAAP`, `SAMWH`, `RPG`, `IonCannonWarhead`, `IonStormWarhead`, `C4Warhead`, `EMEffect`, `PlasmaWH`, and `Gas` (`bullet.cpp`, `combat.cpp`).
- **Game-time FX clocks**: migrates silo Tiberium fill smoothing (`anim.cpp`), stealth shimmer (`stealthfx.cpp`), lightning and ion surge ease (`ion.cpp`), light depth bias, building glow/flicker, headlamp pool easing (`GameClock::Step_Dt`/`Ease_Factor`), and spore clocks (`tactical.cpp`) onto `RenderInterp::Game_Seconds()` so animations pause and scale cleanly with `GameSpeed`.
