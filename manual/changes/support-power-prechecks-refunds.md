---
title: Refuse support power targets before payment and refund failed calls
category: fix
release: 26.12.1
targets:
- type: system
  id: superweapons
  effect: changed
---

A support power checks its target before any credits are taken, and the cursor refuses a spot that would fail,
with the reason in the tooltip and in a message when the spot is clicked: an air raid needs an enemy structure in
its area, a drop needs a cell near the aim where the transport can set down and every kind of passenger can step
out onto ground connected to it (narrow ledges, cliffs and walled pockets are refused), and a seeding run needs
ground that can take its Tiberium or a patch of that Tiberium that can still thicken. Computer players go
through the same checks.

A paid call that still fails is refunded and the player is told the amount: a raid or seeding craft that leaves
the map without firing returns its share of the price, a transport that leaves with passengers aboard returns
their share, and a craft or transport that could not be sent returns its share at once. A transport that has
landed where no passenger can get out leaves instead of waiting for good. A unit that is shot down returns
nothing.
