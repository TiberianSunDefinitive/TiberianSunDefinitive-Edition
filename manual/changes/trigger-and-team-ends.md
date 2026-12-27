---
title: Bring triggers and team scripts to an end
category: fix
release: 26.12.20
targets:
- type: action
  id: TACTION_FORCE_TRIGGER
  effect: changed
- type: action
  id: TACTION_DESTROY_OBJECT
  effect: changed
- type: action
  id: TACTION_CREATE_TEAM
  effect: changed
- type: action
  id: TACTION_REINFORCEMENTS
  effect: changed
- type: action
  id: TACTION_REINFORCEMENTS_SPECIAL
  effect: changed
- type: action
  id: TACTION_RESIZE_PLAYER_VIEW
  effect: changed
- type: event
  id: TEVENT_GLOBAL_SET
  effect: changed
- type: event
  id: TEVENT_GLOBAL_CLEAR
  effect: changed
- type: event
  id: TEVENT_LOCAL_SET
  effect: changed
- type: event
  id: TEVENT_LOCAL_CLEAR
  effect: changed
- type: mission
  id: TMISSION_TEAMCHANGE
  effect: changed
- type: mission
  id: TMISSION_SELF_DESTRUCT
  effect: changed
- type: mission
  id: TMISSION_CENTER_VIEWPOINT
  effect: changed
- type: key
  id: Script
  effect: changed
- type: key
  id: TaskForce
  effect: changed
- type: action
  id: TACTION_DESTROY_TEAM
  effect: changed
- type: event
  id: TEVENT_LEAVES_MAP
  effect: changed
- type: system
  id: ai-team-execution
  effect: changed
---

Triggers that force each other stop at 32 levels or 1,000 forced triggers for one action. A trigger can disband the very team that springs it, and a persistent one on the event Leaves map springs once for each team that goes.

A TeamType without a `Script` or a `TaskForce` raises no team, and a script line that changes a team into one goes on to the next line. A line that centers the view on a team with nobody on the map does nothing, and such a team chooses no structure to regroup at. The action and the script line that destroy objects leave standing what their blow does nothing to, such as a harvester where `HarvesterImmune=yes` is set.

An event that waits for a variable to be set or clear takes one outside its table as clear. An action that would set a playable area without a cell leaves the old one in place.
