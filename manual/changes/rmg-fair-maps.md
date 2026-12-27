---
title: Fairer starts, joined land and mirrored roads on random maps
category: feature
release: 26.12.20
targets:
- type: system
  id: map-generation
  effect: changed
- type: system
  id: world-domination
  effect: changed
---

Random maps of every size, World Domination battlefields included, follow new
placement rules. Every player gets a Tiberium field at the start, and a start
that reaches less than 60% of what the best one has by road gets more. Starts
stay further apart, and they are chosen from land that is open and reachable as
a whole. Land that no vehicle can reach is joined by a ramp or a bridge, or the
terrain is laid out again, and no elevated bridge, tech structure or factory
yard shuts the way between two pieces of land. Towns and houses keep off the
ground around the starts, veinholes keep 25 cells away where there is room, and
houses no longer stand on roads or Tiberium. On mirrored maps the Tiberium
fields, their trees, the dirt roads, the towns and their roads are the same on
every part of the map.

The Cliffs slider gives more full cliffs the higher it stands, and the Cities
slider counts over its whole range. On the three largest sizes several rivers
and lakes share the water, and there are more half plateaus, elevated bridges
and Tiberium fields away from the starts.

A seed, a saved generator setting or a World Domination territory therefore
gives a different map than before. Maps that were saved as map files stay as
they are.
