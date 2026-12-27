---
title: Keep the machines of a network match in step
category: fix
release: 26.12.20
targets:
- type: command
  id: AggressiveStance
  effect: changed
- type: command
  id: HoldGround
  effect: changed
- type: command
  id: HoldFire
  effect: changed
- type: system
  id: out-of-sync-recovery
  effect: changed
- type: system
  id: production
  effect: changed
- type: event
  id: TEVENT_DISCOVERED
  effect: changed
- type: event
  id: TEVENT_HOUSE_DISCOVERED
  effect: changed
- type: event
  id: TEVENT_SELECTED
  effect: changed
- type: mission
  id: TMISSION_GOTO_SHROUD
  effect: changed
---

Every machine takes the stance a player gives a unit. Before, only that player's own machine did, so the unit fought differently there and the match went out of sync. Two more kinds of causes are gone:

- What a machine played earlier in the same run: the special flags of a mission, rules values of an earlier map and the places of soldiers in garrisoned structures do not carry over into a skirmish or a match from the classic network lobby.
- What only one machine knows: its player's waypoint paths and control groups, the size of its view, its sounds and lamps, and a placement its player calls off.

In every kind of game, putting the placement cursor away no longer cancels planned walls that are still to be built.

For map makers: in a network match the events Discovered by player and House Discovered are offered alike on every machine and only for objects of a house no player controls. Selected by player is never offered there, and the script action Goto nearby shroud ends at once.
