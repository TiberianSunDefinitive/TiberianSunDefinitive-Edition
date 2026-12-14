---
title: Computer teams search the unseen start positions first
category: fix
release: 26.12.13
targets:
- type: system
  id: ai-team-execution
  effect: changed
---

Under the Definitive rules, a computer attack team that knows no target now heads first for the map's start positions that it has not seen yet, nearest first: every start the map preview shows, except its own and its allies'. Its scouting walk does not know which of them an enemy took, just as a human player does not, so on a map with more starts than players it may walk to empty starts before it finds the enemy. A start counts as searched once the computer has seen its ground, whoever stands there. Before, an unseen start counted only as 75 cells nearer than it was, so on a large map such as Grand Canyon the team walked from one patch of unseen ground to the next around its own base and rarely found the enemy; and when a team's leader stopped on the way, the house's own reservation of the start sent it back toward home for a while. The same rule serves computer units on a hunt mission that know of nothing to attack, so idle hunters also go to unseen starts, and several teams and hunters of one computer may head for the same start. Campaign missions, Sole Survivor and Horde Defence co-op keep their previous scouting; Horde Defence Versus searches the unseen starts like any other match. This changes the simulation under the Definitive rules.
