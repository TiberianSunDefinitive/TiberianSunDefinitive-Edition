---
title: Play transport load and unload sound effects across ground and air transports
category: feature
release: 26.12.4
targets:
- type: key
  id: TransportEnterSound
  effect: added
- type: key
  id: TransportLeaveSound
  effect: added
- type: key
  id: EnterTransportSound
  effect: changed
- type: key
  id: LeaveTransportSound
  effect: changed
---

Boarding and exiting any transport vehicle or transport aircraft now plays positional sound effects when visible to the local player. Infantry boarding transports, vehicles loading into transports or Carrier/Carryall craft, APC and Subterranean APC unloads, Dropship/Orca Transport passenger exits, and Carryall pickups and drop-offs all trigger the cue without affecting simulation state or firing on off-map spawns.

Per-type `EnterTransportSound=` and `LeaveTransportSound=` take priority, followed by `[AudioVisual]` `TransportEnterSound=` and `TransportLeaveSound=` (which the Definitive ruleset wires to mechanical hatch, hydraulic ramp, and heavy Carryall grapple samples in `SPATIAL.INI`) and stock sound fallbacks for campaigns.
