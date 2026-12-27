---
title: Check orders and drop votes as they are carried out
category: fix
release: 26.12.20
targets:
- type: system
  id: network-packet-validation
  effect: changed
- type: system
  id: reconnect-dialog
  effect: changed
- type: system
  id: walls-and-gates
  effect: changed
- type: format
  id: save-games
  effect: changed
- type: system
  id: observers
  effect: changed
- type: system
  id: waypoint-paths
  effect: changed
- type: action
  id: TACTION_ACTIVATE_FIRESTORM
  effect: changed
---

A house sells only its own walls; in the campaign the player still sells the walls of every house under their control. A placement order names a structure and a cell on the map, a mission order no longer carries the missile mission, and the orders that set the special options or start an animation have no effect in a network game. An order aimed at a cell off the map has no effect either, and an alliance changes only where the match allows it. A player's house cannot raise its Firestorm Defense once it has lost the weapon, by an order or by the trigger action. Infantry on patrol, like vehicles, do not set out for a waypoint with no cell they can reach.

Two requests to save a network match within 300 frames write one file, and the player who asked second reads `The match was saved moments ago.` The Connection slider of the classic options dialog has no effect for an observer.

In a match of two the other player's kick vote alone no longer makes you leave, and the master does not follow another machine's decision to drop it. A hospital or an armory that loses touch with the infantry inside lets it out.
