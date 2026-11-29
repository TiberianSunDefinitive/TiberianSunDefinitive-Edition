---
title: Add a reverse order to the command bar
category: feature
release: 0.2.1
targets:
- type: command
  id: ReverseMove
  effect: added
- type: system
  id: movement-and-terrain
  effect: changed
- type: system
  id: target-selection
  effect: changed
---

Under the Definitive rules the command bar gains a Reverse button after Hold ground, with the
same command on Alt+D. The next map click sends the selected armed Drive and Mech vehicles,
mechs included, rear first to that spot, at `[General] ReverseSpeed` (0.75) times their speed;
a mech plays its walk backwards. A fixed-gun vehicle that fires on the move keeps firing while it
reverses at targets within `[General] ReverseFireArc` (22.5) degrees of the hull. Per unit type, `Reverse=no` refuses the
order. `[General] ReverseMove=yes` turns it on; without it, as on the Classic and CnCNet rules,
the order is a plain move and nothing reverses. Saves made with it are not read by older
builds; older saves load with no unit reversing.
