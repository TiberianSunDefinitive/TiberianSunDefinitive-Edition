---
title: Aim web weapons at enemy infantry only
category: feature
release: 26.12.17
targets:
- type: system
  id: target-selection
  effect: changed
- type: key
  id: Webby
  effect: changed
---

An object with a web weapon in one slot, such as the Cyborg Reaper, now picks it only against infantry that is not allied, not web immune and not already held. Before, it also webbed the ground and its own side's infantry when the player forced an attack on them. A forced attack on a cell, a structure, a vehicle or an allied soldier now fires the other weapon: the Reaper's rockets.

What a web does where it lands is unchanged: every soldier within its radius who is not web immune is held, whatever side it is on. Tiberian Fiends are infantry and are held like any other. Replays with a web weapon fired at the ground or at an ally play differently. Saves keep their format.
