---
title: Charging defenses keep working through low power
category: balance
release: 26.11.3
targets:
- type: key
  id: Charges
  effect: changed
- type: system
  id: power
  effect: changed
- type: key
  id: ChargeThroughLowPower
  effect: added
credit: [ZivDero, dkeeton]
---

Under the Definitive rules, a structure whose primary weapon has `Charges=yes` charges and fires while its house is short of power, unless its type is `Powered=yes` and draws power; such a structure keeps a charge it already holds. `ChargeThroughLowPower=no` in `[General]` restores the full-power requirement. This changes the simulation under the Definitive rules.

dkeeton is credited for the ts-patches change this follows.
