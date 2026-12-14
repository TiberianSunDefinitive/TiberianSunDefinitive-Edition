---
title: Send vehicles to a busy service depot to join its line
category: fix
release: 26.12.15
targets:
- type: system
  id: repair
  effect: changed
---

A service depot that is repairing a vehicle now takes an order for another one. Clicking the busy depot with a
vehicle or a group selected shows the enter cursor and sends the vehicles into the depot's waiting line; before, the
click only selected the depot, so a line formed only from a group sent while the pad was still free.

The line is now served in the order vehicles were sent: a vehicle sent later waits behind those already sent, even
when its waiting cell is nearer the pad. Vehicles sent together go nearest first, then by ID. A waiting vehicle never
drives onto the pad while another has it, moves onto it when it frees in its turn, and leaves the line on any other
order or when destroyed. Harvesters sent by the player use the same line. The computer's own repair trips are
unchanged.

This changes the simulation. Saves carry the order of the line from save stamp 0x00024A; vehicles waiting in a save
made before it go first, nearest first.
