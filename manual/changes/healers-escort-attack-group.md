---
title: Healers follow and treat the group they were ordered to attack with
category: feature
release: 0.2.0
targets:
- type: system
  id: target-selection
  effect: changed
---

When a selection that includes medics or mobile repair vehicles is ordered to
attack an enemy, and at least one other selected unit can attack it, each healer
now follows that group instead of staying where it was. It keeps about three
cells behind the group, on the side away from the enemy, and treats damaged
members it can help (infantry for a medic, vehicles for a repair vehicle),
choosing the nearest and most hurt first. It stops when the group's units are
gone or given other orders, when the fight is over and nobody needs treatment,
or when the healer is given another order or told to stop; it then guards where
it stands. Healers ordered onto an enemy on their own behave as before.
