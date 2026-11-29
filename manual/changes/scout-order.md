---
title: Add a Scout order to the command bar
category: feature
release: 0.2.2
targets:
- type: command
  id: ScoutOrder
  effect: added
---

Under the Definitive rules the command bar gains a Scout button after Reverse, with the same
command on Alt+S. The selected units that can move, other than harvesters, weed eaters and MCVs,
explore by themselves: each is sent ordinary move orders, one leg at a time, toward the nearest
ground the player has not uncovered, and scouts sent together spread out. With nothing left to
uncover they visit what the fog has hidden longest, or without fog tour the start positions, the
far corners and the middle of the map. The legs are chosen on the ordering player's own machine
from that player's view, so other machines see only moves. Any other order ends a unit's scouting;
pressing Scout again on a selection that all scouts stops it. Scouting is not kept in saves. The
order is refused on the Classic and CnCNet rules, where the button is not shown, and on a campaign
map shown whole without fog.
