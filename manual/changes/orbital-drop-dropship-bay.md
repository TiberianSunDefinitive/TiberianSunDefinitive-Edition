---
title: Choose the units of each Orbital Drop wave in the dropship bay
category: feature
release: 0.2.0
targets:
- type: system
  id: v2-hud
  effect: changed
- type: system
  id: starting-forces
  effect: changed
- type: format
  id: keyboard-ini
  effect: changed
- type: format
  id: save-games
  effect: changed
---

In Orbital Drop each player now chooses what their dropships carry. The dropship bay panel shows
two ships of eight seats and eight tons each and a catalog of GDI units with their weight and
price. Clicking a unit buys it into the chosen ship at once; clicking a seat unloads it for a full
refund. Heavier and stronger units unlock with later waves: Jump Jets, APCs, Sensor Arrays, Hover
MLRS, Juggernauts and EMP units from the second wave, the Ghost Stalker, Disruptor and Mammoth
Mk. II from the third, with one Ghost Stalker and one Mammoth Mk. II at a time. Presets fill a
ship in one click, and Repeat Last buys the previous wave again. A wave's cargo is fixed for the
last 10 seconds before it launches. Hold keeps a due wave at the bay; with Standard Waves on (the
default) an empty bay sends the wave's standard manifest as before.

Before the first wave the bay opens in the middle of the battlefield and the match waits until
every player has launched; a network game launches anyway after 45 seconds. During the match the
bay is a drawer at the left edge, opened with its tab or the new `DropshipBay` command (K unless
the keyboard file uses that key), and the game keeps running. The panel works with the mouse and
with the keys it shows. Purchases travel as a new game event that every machine checks.

The catalog, unlock waves, limits, presets, lock time and countdown are set in `DROPSHIP.INI`.
Saves carry each player's bought cargo; saves made before it load with empty bays.
