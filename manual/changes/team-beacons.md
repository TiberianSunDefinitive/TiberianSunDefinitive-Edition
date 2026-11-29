---
title: Leave beacons on the map for your allies, as in Red Alert 2
category: feature
release: 0.2.0
targets:
- type: format
  id: keyboard-ini
  effect: changed
- type: format
  id: save-games
  effect: changed
- type: system
  id: observers
  effect: changed
---

The new Place Beacon command (`PlaceBeacon` in the keyboard file, B unless the file gives that key or command to something else) turns the cursor into a placement marker; a click on the battlefield or the radar leaves a beacon there, and Escape or a right click backs out. A beacon is a pulsing mast and ring in its owner's colour with the owner's name beside it, and a pinging blip on the radar. Only the owner, the houses the owner is allied with and observers see it; an enemy never does. It is drawn over the shroud without revealing anything, cannot be attacked and has no effect on play.

Right after a beacon is placed the message line opens for an optional label of up to 32 characters: Enter confirms it, Escape or Enter on an empty line skips it, and a click anywhere sends what has been typed so far.

A beacon can be removed three ways. Click one of your own beacons, on its mast, ring or name plate, to select it: it gets a white ring and frame, any selected units are dropped, and Delete removes it (Enter labels it again). Point at one of your beacons and press Delete. Or enter beacon mode and right-click one of your beacons; a left click there selects it instead of placing a new one. Delete also works while the label line is still open, and removes the beacon being labelled. Your own beacon shows how to remove it on its name plate while it is selected or under the mouse. Each player may have three beacons standing; beacon mode still opens at the limit so one can be removed, and a fourth is refused with a notice. Allies are told in the message list when a beacon goes up, is labelled or is removed, and hear the sensor ping with it. Beacons work the same in skirmish and the campaign, where only the player sees them.

Placing, removing and labelling a beacon travel as three new game events, so every machine applies them on the same frame and a recording plays them back. A saved game carries the beacons in a stream of its own; saves made before this load with none. The beacon list is not part of the sync checksum, since nothing in the simulation reads it.
