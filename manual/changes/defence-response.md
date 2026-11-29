---
title: Send idle units against an attacker of a nearby structure
category: feature
release: 0.2.14
targets:
- type: system
  id: target-selection
  effect: changed
- type: format
  id: save-games
  effect: changed
---

Under the Definitive rules, when an enemy unit damages a structure of a player or the player's ally,
that player's idle armed units within `DefenceResponse=` cells of both the structure and the attacker
go after the attacker, then walk back to where they stood once it is gone (`[General]`; code default
0, off; the Definitive rules set 8). A unit answers only with at least `DefenceResponseHealth=` of its
strength (code default and Definitive 50%) and a weapon that can hurt the attacker. Units holding
ground, under an order, in a team, harvesters, engineers, spies and medics stay put. Computer players
keep their own base defence.

Infantry within `ArtilleryDucking=` cells of an artillery shell's impact take cover (code default 0,
off; the Definitive rules set 2). Saves keep the post a responding unit returns to.
