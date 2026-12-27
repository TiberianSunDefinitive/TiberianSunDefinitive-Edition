---
title: Vehicular drop pods and dedicated Drop Pod Node art
category: feature
release: 26.12.20
targets:
- type: system
  id: superweapons
  effect: changed
- type: key
  id: DropPodPickCount
  effect: added
- type: key
  id: DropPodElite
  effect: added
- type: key
  id: VehicleDropPod
  effect: added
- type: key
  id: VehicleDropPodWeapon
  effect: added
---

Vehicles delivered by `DropPodLocomotionClass` now descend inside the 3-petal `VPOD` orbital capsule with four approach
facings, generalized GPU plasma/contrail reentry effects, an instant 3-petal touchdown breach animation (`VehicleDropPod=`),
and a tight kinetic impact slam (`VehicleDropPodWeapon=`) instead of infantry descent strafing.

`SuperWeaponTypeClass` supports `Payload=` on `Type=DropPod` powers along with `DropPodPickCount=` (0 drops the whole
list; a positive count selects that many random entries via synced `Random_Pick`) and `DropPodElite=`. Under Definitive
rules, the GDI Tech Center (`GATECH`) grants the paid **Orbital Mech Drop** support power (`GDIVehDropPod`), and the
Drop Pod Node (`GAPLUG4`) receives dedicated plug artwork (`GAPLUG_G`, visually distinct from `GAPLUG1`'s `GAPLUG_D`)
plus a free secondary perk (`DropPodEliteUnit`) that drops one elite vehicle chosen at random from a heavy GDI pool.
