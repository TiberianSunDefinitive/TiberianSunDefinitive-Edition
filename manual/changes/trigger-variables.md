---
title: Map triggers can count and compare
category: feature
release: 26.12.17
targets:
- type: action
  id: TACTION_MODIFY_GLOBAL_CONSTANT
  effect: added
- type: action
  id: TACTION_MODIFY_GLOBAL_GLOBAL
  effect: added
- type: action
  id: TACTION_MODIFY_GLOBAL_LOCAL
  effect: added
- type: action
  id: TACTION_INCREMENT_GLOBAL
  effect: added
- type: action
  id: TACTION_DECREMENT_GLOBAL
  effect: added
- type: action
  id: TACTION_MODIFY_LOCAL_CONSTANT
  effect: added
- type: action
  id: TACTION_MODIFY_LOCAL_GLOBAL
  effect: added
- type: action
  id: TACTION_MODIFY_LOCAL_LOCAL
  effect: added
- type: action
  id: TACTION_INCREMENT_LOCAL
  effect: added
- type: action
  id: TACTION_DECREMENT_LOCAL
  effect: added
- type: action
  id: TACTION_RANDOM_TO_GLOBAL
  effect: added
- type: action
  id: TACTION_RANDOM_TO_LOCAL
  effect: added
- type: action
  id: TACTION_PRINT_GLOBAL
  effect: added
- type: action
  id: TACTION_PRINT_LOCAL
  effect: added
- type: action
  id: TACTION_ADJUST_HOUSE_MODIFIER
  effect: added
- type: action
  id: TACTION_ENABLE_TEMPLATED_TEXT
  effect: added
- type: action
  id: TACTION_DISABLE_TEMPLATED_TEXT
  effect: added
- type: action
  id: TACTION_APPLY_IRON_CURTAIN
  effect: added
- type: action
  id: TACTION_STOP_SOUNDS_AT
  effect: added
- type: action
  id: TACTION_ATTACH_SOUND
  effect: added
- type: action
  id: TACTION_DETACH_SOUND
  effect: added
- type: event
  id: TEVENT_GLOBAL_COMPARE_CONSTANT
  effect: added
- type: event
  id: TEVENT_GLOBAL_COMPARE_GLOBAL
  effect: added
- type: event
  id: TEVENT_GLOBAL_COMPARE_LOCAL
  effect: added
- type: event
  id: TEVENT_GLOBAL_EQUALS_CONSTANT
  effect: added
- type: event
  id: TEVENT_GLOBAL_EQUALS_GLOBAL
  effect: added
- type: event
  id: TEVENT_GLOBAL_EQUALS_LOCAL
  effect: added
- type: event
  id: TEVENT_GLOBAL_GREATER_CONSTANT
  effect: added
- type: event
  id: TEVENT_GLOBAL_GREATER_GLOBAL
  effect: added
- type: event
  id: TEVENT_GLOBAL_GREATER_LOCAL
  effect: added
- type: event
  id: TEVENT_GLOBAL_LESS_CONSTANT
  effect: added
- type: event
  id: TEVENT_GLOBAL_LESS_GLOBAL
  effect: added
- type: event
  id: TEVENT_GLOBAL_LESS_LOCAL
  effect: added
- type: event
  id: TEVENT_LOCAL_COMPARE_CONSTANT
  effect: added
- type: event
  id: TEVENT_LOCAL_COMPARE_GLOBAL
  effect: added
- type: event
  id: TEVENT_LOCAL_COMPARE_LOCAL
  effect: added
- type: event
  id: TEVENT_LOCAL_EQUALS_CONSTANT
  effect: added
- type: event
  id: TEVENT_LOCAL_EQUALS_GLOBAL
  effect: added
- type: event
  id: TEVENT_LOCAL_EQUALS_LOCAL
  effect: added
- type: event
  id: TEVENT_LOCAL_GREATER_CONSTANT
  effect: added
- type: event
  id: TEVENT_LOCAL_GREATER_GLOBAL
  effect: added
- type: event
  id: TEVENT_LOCAL_GREATER_LOCAL
  effect: added
- type: event
  id: TEVENT_LOCAL_LESS_CONSTANT
  effect: added
- type: event
  id: TEVENT_LOCAL_LESS_GLOBAL
  effect: added
- type: event
  id: TEVENT_LOCAL_LESS_LOCAL
  effect: added
- type: event
  id: TEVENT_BUILDINGS_DOES_NOT_EXIST
  effect: added
- type: event
  id: TEVENT_PLAYER_ENTERED
  effect: changed
credit: [ZivDero, Rampastring]
---

Global and local variables now hold a whole number, not only set or clear. New trigger actions change the number, pick a random one or show it, and new events compare it with a fixed number or another variable. The numbers of the globals carry over to the next mission of a campaign. A further action changes a house's firepower, armor, speed, rate of fire, cost or build time, a further event waits until a house has none of a structure, and "Entered by" accepts `-4` for any human player. The numbers and values match those of Vinifera; six more of its actions (133, 134 and 136 to 139) keep their numbers but do nothing. Maps that use none of this play as before.
