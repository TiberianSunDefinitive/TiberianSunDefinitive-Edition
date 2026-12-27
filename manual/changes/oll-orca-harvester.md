---
title: Integrate OLL Civilian Orca Harvester (OH-07) with Offshore Processing Platform aerial docking
category: feature
release: 26.12.20
targets:
- type: system
  id: tiberium
  effect: changed
- type: system
  id: capture
  effect: changed
- type: key
  id: AerialHarvester
  effect: added
- type: key
  id: AerialRefinery
  effect: added
- type: key
  id: DockingAltitude
  effect: added
- type: key
  id: FreeUnitOnCapture
  effect: added
---

The Otani-Lincoln Laboratories Civilian Orca Harvester (`OH07`) is now active under Definitive rules (`YRPARITY.INI`) as an autonomous, indestructible (`Immune=yes`, `LegalTarget=no`, `Owner=Neutral`) civilian aerial harvester paired with the Offshore Processing Platform (`CAPLAT`, `CAPLATE`, `CAPLATW`, `CAPLATN`). Each `CAPLAT*` spawns one civilian `OH07` perched on its cantilevered octagonal helipad (`DockingAltitude=295`) on placement. The craft automatically lifts off over water and land (`CLSID_AirHarvLocomotion`), harvests Tiberium on six powered wheels with its front comb and scroll drum lowered, and flies back to unload at the rig—stocking the rig's tank while neutral and continuing to dock and deliver Tiberium/credits to the rig's owner even after the rig is captured by a player. Added `AerialHarvester=` (`UnitTypeClass`), `AerialRefinery=`, `DockingAltitude=`, and `FreeUnitOnCapture=` (`BuildingTypeClass`), serialized under save stamp `0x00026D`.
