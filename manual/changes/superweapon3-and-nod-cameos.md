---
title: Third building superweapon slot and Nod sidebar cameos
category: feature
release: 26.12.20
targets:
- type: key
  id: SuperWeapon3
  effect: added
- type: key
  id: NodSidebarImage
  effect: added
- type: system
  id: superweapons
  effect: changed
---

Building types now accept `SuperWeapon3=` alongside `SuperWeapon=` and `SuperWeapon2=` to grant a third superweapon, reloaded from rules on save load. Superweapon types also accept `NodSidebarImage=` to supply an alternate sidebar cameo `.SHP` for Nod houses while other houses continue to use `SidebarImage=`.
