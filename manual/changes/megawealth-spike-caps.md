---
title: Cap Megawealth spikes per player and spike income
category: balance
release: 0.2.13
targets:
- type: system
  id: tiberium
  effect: changed
---

A Megawealth match keeps at most four Tiberium Spikes per player on the map: the players take turns, in start order, keeping the spike nearest their start, and the others are removed when the match starts. A spike pays at most 400 credits per game minute, 13 or 14 credits every 30 frames instead of 20; the 1,000 credits on capture stay. Before, every spike the map's Tiberium gave stayed, whatever the number of players, so a two-player match on a large map gave each player more than ten spikes. `MODES.INI` sets the caps in the `[Megawealth]` section as `SpikesPerPlayer=4` and `SpikeIncome=400`; without the keys there is no cap. Orbital Drop is unchanged.
