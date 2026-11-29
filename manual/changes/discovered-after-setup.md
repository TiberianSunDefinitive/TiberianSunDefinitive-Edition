---
title: Discover by player sight range after scenario setup
category: fix
release: 0.2.0
targets:
- type: event
  id: TEVENT_DISCOVERED
  effect: changed
- type: action
  id: TACTION_CHANGE_HOUSE
  effect: changed
- type: system
  id: map-visibility
  effect: changed
---

Play leaves the map unshrouded, so Discovered by player waits until a player-controlled object has the tagged object inside its sight range, offered after setup so the trigger can fire. Change House also transfers the object that sprang the trigger. A house number that names no type still selects that slot in the scenario's house list. In a campaign, an object handed to any player-controlled house counts as the local player's.
