---
title: Add per-type cloak, transport and gate sounds
category: feature
release: 0.2.40
targets:
- type: key
  id: CloakSound
  effect: added
- type: key
  id: UncloakSound
  effect: added
- type: key
  id: EnterTransportSound
  effect: added
- type: key
  id: LeaveTransportSound
  effect: added
- type: key
  id: GateUpSound
  scope: buildingtype
  effect: added
- type: key
  id: GateDownSound
  scope: buildingtype
  effect: added
- type: key
  id: StopSound
  scope: animtype
  effect: added
---

Types can now override global sounds: `CloakSound=`, `UncloakSound=`, `EnterTransportSound=` and `LeaveTransportSound=` on units, infantry, aircraft and buildings, `GateUpSound=` and `GateDownSound=` on buildings, and `StopSound=` on animations (played when the animation ends). An unset key keeps the existing sound.
