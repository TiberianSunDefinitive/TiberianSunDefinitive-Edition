---
title: Limit a turret to a forward arc and bring support craft in from the start side
category: feature
release: 0.2.9
targets:
- type: key
  id: TurretArc
  effect: added
- type: format
  id: save-games
  effect: changed
---

`TurretArc=` on a vehicle type sets how many degrees either side of the hull its turret may turn. The default, 0,
is a full circle. A limited turret stays inside the arc and is carried round when the hull turns. A stopped
vehicle turns its hull toward a target outside the arc; a vehicle firing from its route ignores such targets.
Saves carry the key.

On the Definitive rules, support power aircraft and a flying drop transport enter past the map edge on the
owner's start side: along the line from the map's middle through the owner's start waypoint, or through its
first Construction Yard when it has no start waypoint. An aircraft whose factory pad is taken also arrives
from that side. A support power's Dropship is a legal target for every unit and for hand orders.
