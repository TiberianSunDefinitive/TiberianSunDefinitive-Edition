---
title: Give support powers sounds and send their units off the map
category: feature
release: 0.2.8
targets:
- type: key
  id: LaunchSound
  effect: added
- type: key
  id: ArriveSound
  effect: added
- type: key
  id: EffectSound
  effect: added
- type: key
  id: AreaRadius
  effect: added
- type: format
  id: save-games
  effect: changed
---

A super weapon type takes three sound keys, each a name from the game's sound list. `LaunchSound=` plays to the
owner when a support power fires. `ArriveSound=` plays at the target, for everyone in earshot, as the units are
sent. `EffectSound=` plays at the target of a radar scan, for the owner only. All three default to none. Saves
carry the keys.

A support power's aircraft now fly off the nearest map edge once their job is done and are removed there; on a
map with no margin past that edge they are removed where they are. An emptied tunnelling drop transport burrows
and is removed where it stands. Any support power unit that spends 60 seconds with no destination and
no movement is removed, unless it is a transport that still holds cargo, which is put back to unloading.

`AreaRadius=` sets the radius in cells of the area an air raid acts on around its aim point. A radar scan's
area is its `RevealRadius=`, a seeding run's is its bomb's `SeedRadius=`, and a drop lands on the free cell
nearest its aim point. Air raid aircraft strike enemies inside the area one after another and do not stop
when their first target falls.
