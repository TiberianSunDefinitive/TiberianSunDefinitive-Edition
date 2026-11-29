---
title: Let light infantry and engineers commandeer civilian vehicles
category: feature
release: 0.2.7
targets:
- type: key
  id: Commandeer
  effect: added
- type: key
  id: Commandeerable
  effect: added
- type: system
  id: capture
  effect: changed
- type: format
  id: save-games
  effect: changed
---

An infantry type with `Commandeer=yes` can be ordered onto a vehicle type with `Commandeerable=yes` with the
ordinary enter order. The soldier walks to it and climbs in, and the vehicle joins the soldier's house with no
weapon or other ability added. The vehicle is refused while it or its type is armed, while it belongs to a
house that is not passive (`MultiplayPassive=`), while it is in a scripted team or a team type of its house may
recruit it, while it has a trigger attached or anyone inside, and always when its type deploys by itself. Deploy
puts everyone out beside it and hands the vehicle back to the house it came from. Taking and returning a
vehicle record no kill, loss or score, and a commandeered vehicle cannot be sold. A house that captures or
steals it keeps it once the occupants are out. Only human players can commandeer. Both keys default to `no`;
the Definitive rules set `Commandeer` on the Light Infantry and the Engineer and `Commandeerable` on the
automobile, pickup, school bus, recreational vehicle and both trucks. Saves carry the keys and the house each
vehicle was taken from.
