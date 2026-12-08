---
title: Release 26.12.12 visual, gameplay, HUD, audio, Sole Survivor, and volumetric god rays polish
category: feature
release: 26.12.12
targets:
  - type: system
    id: gpu-world-view
    effect: changed
  - type: system
    id: v2-hud
    effect: changed
  - type: system
    id: v2-shell
    effect: changed
  - type: system
    id: sole-survivor-zone
    effect: changed
  - type: system
    id: ion-storms
    effect: changed
  - type: system
    id: superweapons
    effect: changed
  - type: system
    id: tiberium
    effect: changed
  - type: system
    id: audio-options
    effect: changed
  - type: system
    id: movement-and-terrain
    effect: changed
  - type: system
    id: aircraft-operations
    effect: changed
  - type: system
    id: map-visibility
    effect: changed
  - type: system
    id: veins
    effect: changed
  - type: key
    id: GodRays
    effect: added
  - type: key
    id: BlossomThresholdMin
    effect: added
  - type: key
    id: BlossomThresholdMax
    effect: added
  - type: key
    id: CrystalSelfExposure
    effect: added
  - type: key
    id: SoleSurvivor
    effect: added
  - type: key
    id: GameMode
    effect: added
  - type: key
    id: WaypointFree
    effect: added
---

Comprehensive final polish update covering 34 visual, simulation, HUD, audio, Sole Survivor, terrain, and lighting fixes plus configurable volumetric God Rays across all weather scenarios:

- **Volumetric God Rays (`options.h`, `options.cpp`, `shellsetup.cpp`, `tactical.cpp`, `gpulight.cpp`, `fs_hdrbloom.sc`)**: Adds **Options → Video → World and Effects → God rays** (`On` / `Off`, persisted in `[Video] GodRays`). Renders world-locked, occluder-anchored volumetric light shafts across cliffs and tall structures in all weather scenarios (clear, twilight, moonlight, overcast, rain, snow/blizzard, dust, ion storms, and lightning flashes).
- **Simulation, Gameplay & Pathing (`wheel.cpp`, `wheelturn.h`, `tibflora.cpp`, `super.cpp`, `building.cpp`, `ion.cpp`, `aircraft.cpp`, `fly.cpp`, `droplz.h`, `gamemode.cpp`, `savestamps.h`, `session.cpp`)**: Restores stock wheeled cruising speed with `19/12` sub-lepton accumulation; suppresses enemy superweapon audio/watch alerts for mutual allies; accelerates Tiberium flora mutation (matching `EXPAND99.MIX` `YRPARITY.INI`) with a Riparius blossom stage; makes Seed Tiberium deliver three strictly collinear bombs (`-2.5, 0, +2.5` cells); preserves damage flames and damaged upgrade animations when attaching structure upgrades; enforces the Skirmish/MP `Ion Storms` Off setting across cycles, mutated maps, triggers, and save/load (`SaveStamps::Ion_Storms_Option = 0x000245`); and resolves Orbital Drop dropship LZ contention, airborne climb-and-drop bobbing, overhead false-blocking, and scatter/unload stalls.
- **Audio, Voices & Deployed Vehicles (`deployedvehicle.h`, `voc.cpp`, `ambience.cpp`, `unitchatter.cpp`, `watersplash.h`, `hud.cpp`)**: Deployed vehicles (`Tick Tank`, `Artillery`, `Mobile Sensor Array`) keep vehicle selection/order voices and vehicle cameos; water/shore impacts play distinct splash sounds; and ambient lifeform sounds (`Visceroid`, `Tiberium Fiend`, `Floater`) play reliably independent of `Options.IsAmbient` on the Effects bus with DirectSound fallback while keeping shroud/earshot/herd throttling.
- **v2 HUD, Menus, Cutscenes, Compatibility & Firestorm Map (`hud.cpp`, `shelldraw.cpp`, `unitind.cpp`, `shelldialogs.cpp`, `shellmapsel.cpp`, `renderinterp.cpp`, `conquer.cpp`, `sun.manifest`, `overlayhost.cpp`, `overlaystate.h`)**: Restores 1× world-space pip sizing and compact ammo dots; prevents `NOD`/`OBS` brand header and support-power `READY`/hotkey text cropping while keeping long clock weather captions legible; removes Escape-menu zoom snap, `RenderInterp` pause jump, and `WM_PAINT` flicker; adds active Firestorm drain countdown and amber icon state; adds `DELETE` with confirmation to Archives/Load/Save; plays in-mission cutscenes at capped native resolution with smoothly spinning 2D `GDI.PNG`/`NOD.PNG` faction emblems over a perspective wireframe grid at transmission end; declares modern Windows `<supportedOS>` manifest support and automatically clears obsolete per-user `16BITCOLOR`/`8And16BitTimedPriSync` compatibility shims; and corrects all 18 Firestorm campaign map locations, callout clamps, and `CAMPAIGNMAP.TXT` territories.
- **Sole Survivor 16-Player Mode (`gamemode.cpp`, `shellsetup.cpp`, `shellscore.cpp`, `mpscorelayout.h`, `zonedraw.cpp`, `extrastarts.h`, `shrinkzone.h`, `house.cpp`)**: Expands Sole Survivor inside Skirmish and Multiplayer to up to 16 combatants with spread starts across maps, continuous post-elimination spectating, improved circular shrink-zone rendering on terrain and radar, 16-player end-of-match leaderboards, and LAN/house-slot bounds hardening.
- **GPU Lighting, VFX, Bridges, Veins & Terrain (`fs_worldlight.sc`, `fs_gpusprite.sc`, `fs_cfx.sc`, `fs_gputerrain.sc`, `shaderfx.cpp`, `damagefx.cpp`, `gputerrain.cpp`, `groundvar.h`, `shroudfx.cpp`, `mapbounds.h`, `vein.cpp`)**: Unifies vehicle headlights into terrain-projected tapered beams with shadow/material/voxel illumination; eliminates square light pools, false building damage stripes, bridge snow bleed, and radar/depot low-power animation glitches; reworks EMP sparks, non-ion thunderstorm lightning, glowing dying veins, drop-pod dirt/dust plumes, hover trails, and volumetric explosions; and fixes tunnel/cliff depth sorting, mid-map and border shroud recess without lone-cell leaks, shroud-invariant cliff shadows, and Snow/Stormy Valley LAT transitions, cliff backfills, and tile anti-tiling.
