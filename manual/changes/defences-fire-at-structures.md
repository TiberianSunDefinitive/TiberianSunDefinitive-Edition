---
title: Defences fire at enemy structures, after units and other defences
category: feature
release: 26.12.17
targets:
- type: system
  id: target-selection
  effect: changed
---

In skirmish, Horde Defence and multiplayer matches, defences now fire at enemy structures by themselves. Armed structures, garrisoned buildings that shoot, and deployed Artillery, Juggernauts and Tick Tanks all count as defences, and the rule is the same for a human's and a computer's. Enemy units, aircraft and other defences come first. Any other enemy structure is a target only when none of those is in range, and a defence shooting at one changes to a unit or a defence that comes into range. Before, a human's defences left structures alone without an order, and a computer's could stay on a power plant while units attacked.

A structure is fired at only once its attacker's owner has seen it: a human has explored the ground it stands on, a computer knows of it. Units, aircraft and deployed vehicles in range are fired at whether seen or not. An order to attack a structure still stands until the target is gone or you give another. Walls and unoccupied civilian buildings are not targets of a human's defences, structures that a map's triggers watch are left to your orders, and campaign missions play as before.
