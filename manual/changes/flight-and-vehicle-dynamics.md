---
title: Enable flight dynamics by default and add ground vehicle dynamics and suspension
category: feature
release: 26.12.20
targets:
- type: key
  id: FlightDynamics
  effect: added
- type: key
  id: VehicleDynamics
  effect: added
- type: system
  id: aircraft-operations
  effect: changed
- type: system
  id: movement-and-terrain
  effect: changed
- type: system
  id: rendering
  effect: changed
---

Definitive skirmish, World Domination Tour, and multiplayer matches now run both deterministic flight dynamics and ground vehicle dynamics by default. Classic, CnCNet, and campaign simulation remain unchanged.

Airborne craft (VTOL, HTOL, Dropships, and Jumpjets) use fixed-point Q8/Q12 inertia, turn speed bleed, terrain look-ahead, squadron separation, weather wind push, ballistic spiral crash arcs, and render-only 3D pitch/roll/flare attitude with altitude bands.

Ground vehicles use fixed-point Q8/Q12 payload mass scaling (loaded Harvesters and transports accelerate, climb, brake, and stress thin ice more heavily), surface friction scaling across paved roads, rough ground, mud, snow, and ice, momentum-carrying hill grades, tracked curved-track speed bleed, bounded sub-cell hovercraft cushion drift and unpowered ramp slide, and walker stride cadence with grade scaling. In Modern HD view with Smooth turning enabled, voxel vehicles and 3D walkers add a render-only damped suspension oscillator for throttle squat, brake dive, cornering roll, crest heave, slick-surface slip yaw, and azimuthal weapon-fire hull and barrel recoil.

Both toggles appear under Developer tools (`[Developer] FlightDynamics=` and `[Developer] VehicleDynamics=`, both default `yes`) so skirmish and WDT matches can turn either off for comparison; multiplayer matches always keep both active for lockstep parity. Save stamp `0x00026D` records the latched match flags and deterministic flight/hover velocity state; older saves load with both disabled.
