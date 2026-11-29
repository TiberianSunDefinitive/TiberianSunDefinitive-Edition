---
title: Give vehicles an optional third weapon
category: feature
release: 26.11.12
targets:
- type: system
  id: target-selection
  effect: changed
- type: system
  id: firing-geometry
  effect: changed
---

A vehicle type can carry a third weapon with `Tertiary=`, fired from `TertiaryFireFLH=` (art; `TBarrelLength=` and `TBarrelThickness=` extend it). It is read only when `[General] TertiaryWeapons=yes` (code default no; the Definitive rules set yes) and only for vehicles. The third weapon is a candidate in the usual weapon choice: it is used when it is the better match for the target, when it is in range while the other weapons rearm, or when it is the only one that can hurt the target. One that cannot reach the target does not pull the vehicle in after it. It never fires at air unless its projectile allows. It has a rearm timer of its own, fires single shots, and does not delay the other two weapons. Types without `Tertiary=` are unchanged.

The Mammoth Mk. II gains a chain gun with the component tower Vulcan's damage (5), rate of fire (a shot every 6 to 8 frames) and range (6), strong against infantry and light vehicles and weak against heavy armour and structures. The third weapon's timer is kept in saves (save format 0x00023A; older saves load with it ready) and in the checksum, and the new save format also changes the network build id, so mixed builds cannot join one match. With `TertiaryIndependent=yes` the third weapon works as an automated turret with a target of its own (see the record for that key).
