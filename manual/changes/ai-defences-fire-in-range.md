---
title: Computer defences fire at any unit in their weapon range
category: fix
release: 26.12.17
targets:
- type: system
  id: target-selection
  effect: changed
---

A computer player's defensive structures now fire at any enemy unit or aircraft in their weapon range, as a human player's do. Before, they fired only at what their owner could see, and several of them reach further than they see: a Component Tower sees 4 cells, while its RPG upgrade reaches 8 and its SAM upgrade 15, and a SAM site sees 10 cells and reaches 15. Jump jet infantry (the Horde's flying soldiers and an ordinary player's alike) could hover, aircraft pass, and vehicles and soldiers stand in range out of sight and never be shot at. A human player's structures were never affected. It applies to every computer player in skirmish and multiplayer matches, classic AI and Horde Defence allies included. Cloaked units stay hidden from these structures as from a human player's, and a computer does not otherwise learn of a unit because one of its structures aims at it. A computer's deployed Artillery, Juggernauts and Tick Tanks count as defensive structures here. An enemy structure is still a target only once the computer has seen it, except a deployed vehicle, which counts as a unit. Units on the move still fire only at what their owner knows of, and campaign missions play as before.
