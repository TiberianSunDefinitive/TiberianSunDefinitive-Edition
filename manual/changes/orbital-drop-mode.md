---
title: Add the Orbital Drop game mode
category: feature
release: 0.2.0
targets:
- type: system
  id: starting-forces
  effect: changed
- type: system
  id: aircraft-operations
  effect: changed
- type: format
  id: keyboard-ini
  effect: changed
- type: format
  id: save-games
  effect: changed
---

Orbital Drop is a skirmish and network mode in which every player and computer plays GDI and nobody builds a base. Each player starts with a Dropship Bay, the bay cut from the original game, on its start position, and is reinforced by dropship waves on a timer of its own: every 60 real seconds a dropship (two for the first wave, from the fourth wave on, and while the player holds two bays) flies in from the nearest map edge with a fixed manifest, lands in front of the bay, unloads and leaves. Each wave is paid for from the player's credits; a player short of credits gets the units it can afford, or waits. Every intact bay pays 200 credits every 10 seconds. Three neutral drop zones are marked on the map; a team alone in one is paid 150 credits every 5 seconds for it and has its waves brought forward. Two Tiberium Spikes per player can be captured with engineers. A player whose bays are all lost keeps playing: the stipend stops, and light waves come only while its team holds a drop zone, landing there. The last team with units or structures wins.

The new Set Landing Zone command (`SetDropZone` in the keyboard file, L unless the file gives that key or command to something else) turns the next click into a landing zone order: open, explored ground at least six cells from every enemy bay. Waves sent there cost 200 credits more unless the team holds two drop zones. A click on the player's own bay sends the waves back to the bay. The order travels as a new game event. The mode's readout at the top of the battlefield shows the next wave's countdown and cost, bays and zones held, where the waves land and who holds each zone.

Mode, bay and wave values are set in `MODES.INI` (`[OrbitalDrop]`) and `DROPSHIP.INI`, beside the game. Saves carry the mode's state; saves made before it load with the mode cleared.
